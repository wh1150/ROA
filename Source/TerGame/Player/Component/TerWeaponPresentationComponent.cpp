// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerWeaponPresentationComponent.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifyQueue.h"
#include "Character/TerPresentationMesh.h"
#include "Character/BodyPart/TerTailSheathComponent.h"
#include "Character/BodyPart/TerWingMountComponent.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Player/Combat/PlayerAttack/TerPlayerAttackComponent.h"
#include "TransformMotion/TerFloatingMotionComponent.h"
#include "TransformMotion/TerTransformFollowComponent.h"
#include "TransformMotion/TerPresentationActor.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "TransformMotion/TerTransformTransitionComponent.h"
#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TransformMotion/TerWeaponScarComponent.h"
#include "TransformMotion/TerWeaponTrailComponent.h"
#include "TransformMotion/Effect/TerPresentationTransitionEffect_Dissolve.h"
#include "TransformMotion/TerChargedSheathComponent.h"
#include "TransformMotion/Effect/TerPresentationTransitionEffect_Move.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWeaponPresentationComponent)

namespace TerWeaponPresentationComponentPrivate
{
	struct FEffectSnapshot
	{
		FEffectSnapshot(UTerPresentationTransitionEffect* InEffect, const uint64 InSerial)
			: Effect(InEffect)
			, Serial(InSerial)
			, KeepAlive(InEffect)
		{
		}

		TObjectPtr<UTerPresentationTransitionEffect> Effect;
		uint64 Serial = 0;
		TStrongObjectPtr<UTerPresentationTransitionEffect> KeepAlive;
	};

	const UTerPresentationTransitionEffect_Dissolve* FindRealDissolve(const TArray<TObjectPtr<UTerPresentationTransitionEffect>>& Templates)
	{
		for (const UTerPresentationTransitionEffect* Template : Templates)
		{
			const UTerPresentationTransitionEffect_Dissolve* Dissolve = Cast<UTerPresentationTransitionEffect_Dissolve>(Template);
			if (Dissolve && Dissolve->GetEffectTarget() == ETerPresentationEffectTarget::Real && !Dissolve->ParameterName.IsNone())
			{
				return Dissolve;
			}
		}
		return nullptr;
	}

	void GatherTargetMeshes(const AActor* PresentationActor, UMeshComponent* FallbackMesh, TArray<TObjectPtr<UMeshComponent>>& OutMeshes)
	{
		OutMeshes.Reset();
		if (PresentationActor)
		{
			const TInlineComponentArray<UMeshComponent*> Meshes(PresentationActor);
			const auto* Sheath = PresentationActor->FindComponentByClass<UTerChargedSheathComponent>();
			for (UMeshComponent* Mesh : Meshes)
			{
				if (!Sheath || !Sheath->ControlsMesh(Mesh)) OutMeshes.Add(Mesh);
			}
		}
		else if (FallbackMesh)
		{
			OutMeshes.Add(FallbackMesh);
		}
	}
}

UTerWeaponPresentationComponent::UTerWeaponPresentationComponent()
{
	// Ticks only while transition effect units run.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

const UTerPresentationTransitionEffect_Dissolve* UTerWeaponPresentationComponent::GetDissolveForActor(const ATerPresentationActor* Actor, bool bDisappearing) const
{
	for (const auto& Pair : PresentedMeshes)
	{
		if (Pair.Value.PresentationActor == Actor)
		{
			for (const UTerPresentationTransitionEffect* Template : Pair.Value.TransitionEffects)
			{
				const auto* Effect = Cast<UTerPresentationTransitionEffect_Dissolve>(Template);
				const auto Target = bDisappearing ? ETerPresentationEffectTarget::Ghost : ETerPresentationEffectTarget::Real;
				if (Effect && Effect->GetEffectTarget() == Target && !Effect->ParameterName.IsNone()) return Effect;
			}
		}
	}
	return nullptr;
}

USceneComponent* UTerWeaponPresentationComponent::GetStowedAnchorForActor(const ATerPresentationActor* Actor) const
{
	for (const auto& Pair : PresentedMeshes)
	{
		if (Pair.Value.PresentationActor == Actor) return Pair.Value.FloatingMotionComponent;
	}
	return nullptr;
}

bool UTerWeaponPresentationComponent::SetEquipmentVisual(
	const FTerEquipmentSlot EquipmentSlot,
	TSubclassOf<ATerPresentationActor> PresentationActorClass,
	const FName StowedTargetSocketName,
	const FTransform& StowedTargetTransform,
	const FTerTransformFollowSettings& FollowSettings,
	const FTerFloatingMotionSettings& FloatingMotionSettings,
	const FTransform& ActionRelativeTransform,
	const TArray<UTerPresentationTransitionEffect*>& TransitionEffects)
{
	if (bClearingPresentedMeshes || !EquipmentSlot.IsValid() || !PresentationActorClass || !GetOwner() || !GetWorld())
	{
		return false;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = GetOwner();
	SpawnParameters.Instigator = GetOwner()->GetInstigator();
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATerPresentationActor* PresentationActor = GetWorld()->SpawnActor<ATerPresentationActor>(
		PresentationActorClass, GetOwner()->GetActorTransform(), SpawnParameters);
	if (!IsValid(PresentationActor))
	{
		return false;
	}
	const bool bInitialized = InitializePresentedMesh(
		EquipmentSlot,
		PresentationActor->GetMeshComponent(),
		StowedTargetSocketName,
		StowedTargetTransform,
		FollowSettings,
		FloatingMotionSettings,
		ActionRelativeTransform,
		TransitionEffects,
		PresentationActor);
	if (!bInitialized && IsValid(PresentationActor))
	{
		PresentationActor->Destroy();
	}
	return bInitialized;
}

bool UTerWeaponPresentationComponent::SetEquipmentSkeletalVisual(
	const FTerEquipmentSlot EquipmentSlot,
	USkeletalMesh* PresentationMesh,
	const FName StowedTargetSocketName,
	const FTransform& StowedTargetTransform,
	const FTerTransformFollowSettings& FollowSettings,
	const FTerFloatingMotionSettings& FloatingMotionSettings,
	const FTransform& ActionRelativeTransform,
	const TArray<UTerPresentationTransitionEffect*>& TransitionEffects)
{
	if (bClearingPresentedMeshes || !EquipmentSlot.IsValid() || !PresentationMesh || !GetOwner())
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
		ActionRelativeTransform,
		TransitionEffects);
}

bool UTerWeaponPresentationComponent::ClearEquipmentVisual(const FTerEquipmentSlot EquipmentSlot)
{
	if (!PresentedMeshes.Contains(EquipmentSlot))
	{
		return false;
	}
	RemovePresentedMesh(EquipmentSlot);
	return true;
}

bool UTerWeaponPresentationComponent::SetWeaponPresentationState(
	const FTerEquipmentSlot EquipmentSlot,
	const ETerWeaponPresentationState PresentationState,
	const UTerAttackMotionData* AttackMotion,
	const FName ActionSocketOverride)
{
	return SetWeaponPresentationStateWithAction(
		EquipmentSlot,
		PresentationState,
		!ActionSocketOverride.IsNone() ? ActionSocketOverride : (AttackMotion ? AttackMotion->ActionSocketName : NAME_None),
		FTransform::Identity,
		AttackMotion ? AttackMotion->AttackTag : FGameplayTag());
}

bool UTerWeaponPresentationComponent::SetWeaponPresentationStateWithAction(
	const FTerEquipmentSlot EquipmentSlot,
	const ETerWeaponPresentationState PresentationState,
	const FName MotionActionSocketName,
	const FTransform& MotionActionRelativeTransform,
	const FGameplayTag& ActionTag)
{
	if (PresentationState == ETerWeaponPresentationState::Action &&
		ActionEquipmentSlot.IsValid() && ActionEquipmentSlot != EquipmentSlot)
	{
		if (!SetWeaponPresentationState(ActionEquipmentSlot, ETerWeaponPresentationState::Stowed))
		{
			return false;
		}
	}

	FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry || Entry->bRemoving || !Entry->MeshComponent)
	{
		return false;
	}

	const FName ActionSocketName = MotionActionSocketName;
	const FTransform ActionRelativeTransform = Entry->ActionRelativeTransform * MotionActionRelativeTransform;
	const bool bStateChanged = Entry->PresentationState != PresentationState;
	if (!bStateChanged && (PresentationState != ETerWeaponPresentationState::Action ||
		(Entry->ActionSocketName == ActionSocketName &&
			Entry->ActiveActionRelativeTransform.Equals(ActionRelativeTransform))))
	{
		ActionEquipmentSlot = PresentationState == ETerWeaponPresentationState::Action ? EquipmentSlot :
			(ActionEquipmentSlot == EquipmentSlot ? FTerEquipmentSlot() : ActionEquipmentSlot);
		SyncAttackTraceWeaponMesh();
		return true;
	}

	const uint64 EntrySerial = Entry->EntrySerial;
	uint64 AttachOperationSerial = 0;
	const FName PreviousActionSocketName = Entry->ActionSocketName;
	const FTransform PreviousActionRelativeTransform = Entry->ActiveActionRelativeTransform;
	Entry->ActionSocketName = ActionSocketName;
	Entry->ActiveActionRelativeTransform = ActionRelativeTransform;
	if (!AttachPresentedMesh(*Entry, PresentationState, false, ActionTag, &AttachOperationSerial))
	{
		Entry = FindEntry(EntrySerial);
		if (Entry && Entry->OperationSerial == AttachOperationSerial)
		{
			Entry->ActionSocketName = PreviousActionSocketName;
			Entry->ActiveActionRelativeTransform = PreviousActionRelativeTransform;
		}
		return false;
	}
	// Effect units may run Blueprint code, so the entry is looked up again.
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != AttachOperationSerial)
	{
		return false;
	}

	ActionEquipmentSlot = PresentationState == ETerWeaponPresentationState::Action ? EquipmentSlot :
		(ActionEquipmentSlot == EquipmentSlot ? FTerEquipmentSlot() : ActionEquipmentSlot);
	SyncAttackTraceWeaponMesh();
	if (bStateChanged)
	{
		// Weapon smears only live in the Action state, so leaving it cuts them off immediately.
		if (PresentationState != ETerWeaponPresentationState::Action && Entry->PresentationActor)
		{
			Entry->PresentationActor->ResetSmearRequests();
			Entry->PresentationActor->GetTrailComponent()->StopTrails();
		}
		OnWeaponPresentationStateChanged.Broadcast(EquipmentSlot, PresentationState);
		ReceiveWeaponPresentationStateChanged(EquipmentSlot, PresentationState);
	}
	return true;
}

UMeshComponent* UTerWeaponPresentationComponent::GetPresentedMesh(const FTerEquipmentSlot EquipmentSlot) const
{
	const FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	return Entry ? Entry->MeshComponent : nullptr;
}

ATerPresentationActor* UTerWeaponPresentationComponent::GetPresentedActor(const FTerEquipmentSlot EquipmentSlot) const
{
	const FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	return Entry ? Entry->PresentationActor : nullptr;
}

void UTerWeaponPresentationComponent::GetHandPresentedMeshes(TArray<TObjectPtr<UMeshComponent>>& OutMeshes,
	const bool bIncludeTransitioning) const
{
	OutMeshes.Reset();
	const FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(ActionEquipmentSlot);
	const UTerTransformTransitionComponent* Transition = Entry ? Entry->TransitionComponent.Get() : nullptr;
	if (!Entry || Entry->bRemoving || Entry->PresentationState != ETerWeaponPresentationState::Action
		|| !IsValid(Transition) || Entry->ActionSocketName.IsNone()
		|| Transition->GetAttachSocketName() != Entry->ActionSocketName
		|| Transition->GetAttachParent() != TerPresentationMesh::FindWithSocket(GetOwner(), Entry->ActionSocketName))
	{
		return;
	}
	if (!bIncludeTransitioning)
	{
		if (Transition->GetTransitionState() != ETerTransformTransitionState::Idle
			|| !Transition->GetRelativeTransform().Equals(Entry->ActiveActionRelativeTransform)
			|| GetRealVisibility(*Entry) <= UE_SMALL_NUMBER)
		{
			return;
		}
		for (const UTerPresentationTransitionEffect* Effect : Entry->ActiveRealEffects)
		{
			if (IsValid(Effect) && Effect->DrivesRealTransform())
			{
				return;
			}
		}
	}
	TerWeaponPresentationComponentPrivate::GatherTargetMeshes(Entry->PresentationActor, Entry->MeshComponent, OutMeshes);
}

bool UTerWeaponPresentationComponent::IsPresentedMesh(const UMeshComponent* Mesh) const
{
	if (!IsValid(Mesh))
	{
		return false;
	}
	for (const auto& Pair : PresentedMeshes)
	{
		const FTerPresentedMeshEntry& Entry = Pair.Value;
		if (Entry.MeshComponent == Mesh || (Entry.PresentationActor && Mesh->GetOwner() == Entry.PresentationActor))
		{
			return true;
		}
	}
	return false;
}

bool UTerWeaponPresentationComponent::StartNotifySmear(USkeletalMeshComponent* MeshComponent,
	const FAnimNotifyEventReference& EventReference, UTerSmearEffectPreset* EffectPreset)
{
	ATerPresentationActor* PresentationActor = GetPresentedActor(ActionEquipmentSlot);
	if (!IsValid(PresentationActor) || !MeshComponent || !EventReference.GetNotify())
	{
		return false;
	}

	SmearNotifyRequests.RemoveAll([](const FTerWeaponSmearNotifyRequest& Request)
	{
		return !Request.MeshComponent.IsValid() || !Request.PresentationActor.IsValid();
	});
	const UE::Anim::FAnimNotifyMontageInstanceContext* MontageContext =
		EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	const int32 MontageInstanceId = MontageContext ? MontageContext->MontageInstanceID : INDEX_NONE;
	if (SmearNotifyRequests.ContainsByPredicate([&](const FTerWeaponSmearNotifyRequest& Request)
	{
		return Request.MeshComponent.Get() == MeshComponent && Request.NotifyEvent == EventReference.GetNotify() &&
			Request.MontageInstanceId == MontageInstanceId;
	}))
	{
		return true;
	}

	const int32 RequestId = PresentationActor->StartSmearRequest(
		EffectPreset ? EffectPreset : PresentationActor->AttackSmearEffectPreset.Get());
	if (RequestId == INDEX_NONE)
	{
		return false;
	}
	FTerWeaponSmearNotifyRequest& Request = SmearNotifyRequests.AddDefaulted_GetRef();
	Request.MeshComponent = MeshComponent;
	Request.PresentationActor = PresentationActor;
	Request.NotifyEvent = EventReference.GetNotify();
	Request.MontageInstanceId = MontageInstanceId;
	Request.RequestId = RequestId;
	return true;
}

bool UTerWeaponPresentationComponent::EndNotifySmear(USkeletalMeshComponent* MeshComponent,
	const FAnimNotifyEventReference& EventReference)
{
	const UE::Anim::FAnimNotifyMontageInstanceContext* MontageContext =
		EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	const int32 MontageInstanceId = MontageContext ? MontageContext->MontageInstanceID : INDEX_NONE;
	const int32 Index = SmearNotifyRequests.IndexOfByPredicate([&](const FTerWeaponSmearNotifyRequest& Request)
	{
		return Request.MeshComponent.Get() == MeshComponent && Request.NotifyEvent == EventReference.GetNotify() &&
			Request.MontageInstanceId == MontageInstanceId;
	});
	if (Index == INDEX_NONE)
	{
		return false;
	}
	const FTerWeaponSmearNotifyRequest Request = SmearNotifyRequests[Index];
	SmearNotifyRequests.RemoveAt(Index);
	if (ATerPresentationActor* PresentationActor = Request.PresentationActor.Get())
	{
		PresentationActor->EndSmearRequest(Request.RequestId);
	}
	return true;
}

void UTerWeaponPresentationComponent::StartNotifyTrail(USkeletalMeshComponent* MeshComponent,
	const FAnimNotifyEventReference& EventReference, UNiagaraSystem* OverrideSystem)
{
	ATerPresentationActor* Weapon = GetActionPresentedActor();
	if (IsValid(Weapon) && !Weapon->IsActorBeingDestroyed())
	{
		UTerWeaponTrailComponent* Trail = Weapon->GetTrailComponent();
		if (IsValid(Trail) && !Trail->IsBeingDestroyed())
		{
			Trail->BeginNotifyTrail(MeshComponent, EventReference, OverrideSystem);
		}
	}
}

void UTerWeaponPresentationComponent::UpdateNotifyTrail(USkeletalMeshComponent* MeshComponent,
	const UAnimNotifyState* NotifyState, const FAnimNotifyEventReference& EventReference, const float DeltaSeconds)
{
	// Requests stay on the weapon that started them, even if the Action slot changed during the notify.
	for (const auto& Pair : PresentedMeshes)
	{
		ATerPresentationActor* Weapon = Pair.Value.PresentationActor;
		if (IsValid(Weapon) && !Weapon->IsActorBeingDestroyed())
		{
			UTerWeaponTrailComponent* Trail = Weapon->GetTrailComponent();
			if (IsValid(Trail) && !Trail->IsBeingDestroyed())
			{
				Trail->UpdateNotifyTrail(MeshComponent, NotifyState, EventReference, DeltaSeconds);
			}
		}
	}
}

void UTerWeaponPresentationComponent::EndNotifyTrail(USkeletalMeshComponent* MeshComponent,
	const UAnimNotifyState* NotifyState, const FAnimNotifyEventReference& EventReference)
{
	// End the original weapon's request even if the Action slot changed during the notify.
	for (const auto& Pair : PresentedMeshes)
	{
		ATerPresentationActor* Weapon = Pair.Value.PresentationActor;
		if (IsValid(Weapon) && !Weapon->IsActorBeingDestroyed())
		{
			UTerWeaponTrailComponent* Trail = Weapon->GetTrailComponent();
			if (IsValid(Trail) && !Trail->IsBeingDestroyed())
			{
				Trail->EndNotifyTrail(MeshComponent, NotifyState, EventReference);
			}
		}
	}
}

void UTerWeaponPresentationComponent::BeginPlay()
{
	bClearingPresentedMeshes = false;
	Super::BeginPlay();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		WeaponStowListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerPlayerWeaponStowMessage>(
			TerPlayerTags::Message_Player_WeaponStow, this, &ThisClass::HandleWeaponStowMessage);
	}
}

void UTerWeaponPresentationComponent::HandleWeaponStowMessage(FGameplayTag Channel, const FTerPlayerWeaponStowMessage& Message)
{
	// The action keeps its own stow when it ends; by then the weapon is already Stowed and nothing happens.
	if (Message.Character == GetOwner() && ActionEquipmentSlot.IsValid())
	{
		SetWeaponPresentationState(ActionEquipmentSlot, ETerWeaponPresentationState::Stowed);
	}
}

void UTerWeaponPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	WeaponStowListener.Unregister();
	ClearPresentedMeshes();
	Super::EndPlay(EndPlayReason);
}

void UTerWeaponPresentationComponent::OnComponentDestroyed(const bool bDestroyingHierarchy)
{
	WeaponStowListener.Unregister();
	ClearPresentedMeshes();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UTerWeaponPresentationComponent::ClearPresentedMeshes()
{
	bClearingPresentedMeshes = true;
	TArray<FTerEquipmentSlot> EquipmentSlots;
	PresentedMeshes.GetKeys(EquipmentSlots);
	for (const FTerEquipmentSlot EquipmentSlot : EquipmentSlots)
	{
		RemovePresentedMesh(EquipmentSlot);
	}
}

void UTerWeaponPresentationComponent::ReceiveWeaponPresentationStateChanged_Implementation(
	const FTerEquipmentSlot EquipmentSlot,
	const ETerWeaponPresentationState PresentationState)
{
	(void)PresentationState;
	if (UMeshComponent* MeshComponent = GetPresentedMesh(EquipmentSlot))
	{
		const FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
		// The mesh only: children such as the avoidance shape keep their own visibility.
		MeshComponent->SetVisibility(true);
		MeshComponent->SetHiddenInGame(Entry && Entry->bStowedHidden);
	}
}

bool UTerWeaponPresentationComponent::InitializePresentedMesh(
	const FTerEquipmentSlot EquipmentSlot,
	UMeshComponent* MeshComponent,
	const FName StowedTargetSocketName,
	const FTransform& StowedTargetTransform,
	const FTerTransformFollowSettings& FollowSettings,
	const FTerFloatingMotionSettings& FloatingMotionSettings,
	const FTransform& ActionRelativeTransform,
	const TArray<UTerPresentationTransitionEffect*>& TransitionEffects,
	ATerPresentationActor* PresentationActor)
{
	AActor* Owner = GetOwner();
	USceneComponent* RootComponent = Owner ? Owner->GetRootComponent() : nullptr;
	const FTerPresentedMeshEntry* ExistingEntry = PresentedMeshes.Find(EquipmentSlot);
	if (bClearingPresentedMeshes || (ExistingEntry && ExistingEntry->bRemoving))
	{
		return false;
	}
	if (!MeshComponent || !Owner || !RootComponent)
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' requires an owner root component."), *GetNameSafe(Owner));
		return false;
	}

	RemovePresentedMesh(EquipmentSlot);
	if (bClearingPresentedMeshes)
	{
		return false;
	}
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
	FollowComponent->SetAvoidanceShape(PresentationActor ? PresentationActor->GetAvoidanceShape() : nullptr);
	FollowComponent->OnTeleported.AddUObject(this, &UTerWeaponPresentationComponent::HandleFollowTeleported, EquipmentSlot);
	Owner->AddInstanceComponent(FloatingMotionComponent);
	FloatingMotionComponent->SetupAttachment(FollowComponent);
	FloatingMotionComponent->RegisterComponent();
	FloatingMotionComponent->AddTickPrerequisiteComponent(FollowComponent);
	Owner->AddInstanceComponent(TransitionComponent);
	TransitionComponent->SetupAttachment(FloatingMotionComponent);
	TransitionComponent->RegisterComponent();
	bool bAttached = true;
	if (PresentationActor)
	{
		bAttached = PresentationActor->AttachToComponent(TransitionComponent, FAttachmentTransformRules::SnapToTargetIncludingScale);
	}
	else
	{
		Owner->AddInstanceComponent(MeshComponent);
		MeshComponent->SetupAttachment(TransitionComponent);
		MeshComponent->RegisterComponent();
	}

	FTerPresentedMeshEntry& Entry = PresentedMeshes.Add(EquipmentSlot);
	Entry.EntrySerial = ++NextRunSerial;
	Entry.PresentationActor = PresentationActor;
	Entry.MeshComponent = MeshComponent;
	Entry.FollowComponent = FollowComponent;
	Entry.FloatingMotionComponent = FloatingMotionComponent;
	Entry.TransitionComponent = TransitionComponent;
	Entry.StowedTargetSocketName = StowedTargetSocketName;
	Entry.StowedTargetTransform = StowedTargetTransform;
	Entry.FollowSettings = FollowSettings;
	Entry.FloatingMotionSettings = FloatingMotionSettings;
	Entry.ActionRelativeTransform = ActionRelativeTransform;
	for (UTerPresentationTransitionEffect* TransitionEffect : TransitionEffects)
	{
		if (TransitionEffect)
		{
			Entry.TransitionEffects.Add(TransitionEffect);
		}
	}
	if (!bAttached || !AttachPresentedMesh(Entry, ETerWeaponPresentationState::Stowed, true))
	{
		RemovePresentedMesh(EquipmentSlot);
		return false;
	}
	return true;
}

bool UTerWeaponPresentationComponent::AttachPresentedMesh(
	FTerPresentedMeshEntry& InitialEntry,
	const ETerWeaponPresentationState PresentationState,
	const bool bSnapToTarget,
	const FGameplayTag& ActionTag,
	uint64* OutOperationSerial)
{
	FTerPresentedMeshEntry* Entry = &InitialEntry;
	const uint64 EntrySerial = Entry->EntrySerial;
	const uint64 OperationSerial = ++NextRunSerial;
	Entry->OperationSerial = OperationSerial;
	if (OutOperationSerial)
	{
		*OutOperationSerial = OperationSerial;
	}

	UMeshComponent* MeshComponent = Entry->MeshComponent;
	UTerTransformTransitionComponent* TransitionComponent = Entry->TransitionComponent;
	AActor* Owner = GetOwner();
	if (!MeshComponent || !TransitionComponent || !Owner)
	{
		return false;
	}
	if (!Entry->FollowComponent || !Entry->FloatingMotionComponent)
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' is missing stowed presentation components."), *GetNameSafe(Owner));
		return false;
	}

	ETerWeaponPresentationState PreviousState = Entry->PresentationState;
	if (!bSnapToTarget && PreviousState == ETerWeaponPresentationState::Stowed &&
		PresentationState == ETerWeaponPresentationState::Action && TakeBackRecentStow(*Entry))
	{
		PreviousState = ETerWeaponPresentationState::Action;
	}

	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return false;
	}
	const bool bStowing = !bSnapToTarget && PreviousState == ETerWeaponPresentationState::Action &&
		PresentationState == ETerWeaponPresentationState::Stowed;
	Entry->StowedFromTime = -1.0;
	Entry->StowedFromGhost.Reset();
	if (const UWorld* World = GetWorld(); bStowing && World)
	{
		Entry->StowedFromTime = World->GetTimeSeconds();
		Entry->StowedFromTransform = TransitionComponent->GetComponentTransform();
	}

	// Drawing keeps the ghost on its previous anchor; stowing leaves it in world space.
	USceneComponent* PreviousParent = TransitionComponent->GetAttachParent();
	const FName PreviousSocketName = TransitionComponent->GetAttachSocketName();
	const FTransform PreviousTransform = Entry->PresentationActor
		? Entry->PresentationActor->GetActorTransform()
		: TransitionComponent->GetComponentTransform();
	const float RealVisibility = GetRealVisibility(*Entry);
	// A new hand socket in Action only moves the weapon; units that change its look keep running.
	const bool bHandSocketChange = !bSnapToTarget && PreviousState == ETerWeaponPresentationState::Action &&
		PresentationState == ETerWeaponPresentationState::Action;
	StopRealEffects(*Entry, ETerPresentationEffectStopReason::Superseded, bHandSocketChange);
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return false;
	}

	TransitionComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	USceneComponent* TransitionTargetComponent = nullptr;
	FName TransitionTargetSocketName = NAME_None;
	FTransform TransitionTargetRelativeTransform = FTransform::Identity;

	if (PresentationState == ETerWeaponPresentationState::Stowed)
	{
		if (USceneComponent* SheathAnchor = FindStowAnchor(Owner, Entry->StowedTargetSocketName))
		{
			SeatOnSheath(*Entry, SheathAnchor);
		}
		else if (!ReturnToFloatingAnchor(*Entry, true))
		{
			return false;
		}
		Entry->FollowComponent->SetFollowEnabled(!Entry->bSheathed);
		Entry->FloatingMotionComponent->SetFloatingMotionEnabled(!Entry->bSheathed);
		TransitionTargetComponent = Entry->FloatingMotionComponent;
	}
	else
	{
		USceneComponent* AttachParent = Owner->GetRootComponent();
		FName AttachSocketName = NAME_None;
		if (!Entry->ActionSocketName.IsNone())
		{
			if (USkeletalMeshComponent* CharacterMesh = TerPresentationMesh::FindWithSocket(Owner, Entry->ActionSocketName);
				CharacterMesh && CharacterMesh->DoesSocketExist(Entry->ActionSocketName))
			{
				AttachParent = CharacterMesh;
				AttachSocketName = Entry->ActionSocketName;
			}
			else
			{
				UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not find action socket '%s'; attaching to the character root."), *GetNameSafe(Owner), *Entry->ActionSocketName.ToString());
			}
		}

		if (!AttachParent)
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' has no root component to attach to."), *GetNameSafe(Owner));
			return false;
		}

		TransitionTargetComponent = AttachParent;
		TransitionTargetSocketName = AttachSocketName;
		TransitionTargetRelativeTransform = Entry->ActiveActionRelativeTransform;
	}

	if (!TransitionComponent->AttachToComponent(
		TransitionTargetComponent,
		FAttachmentTransformRules::KeepWorldTransform,
		TransitionTargetSocketName))
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not attach its transition component to the target."), *GetNameSafe(Owner));
		return false;
	}

	TransitionComponent->CancelTransition();
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return false;
	}
	bool bTransformDriven = false;
	if (bHandSocketChange)
	{
		// Without a strategy the weapon simply snaps to the new socket.
		if (TransitionStrategy)
		{
			int32 TransitionRevision = INDEX_NONE;
			bTransformDriven = TransitionComponent->BeginTransitionToComponent(
				TransitionTargetComponent,
				TransitionTargetSocketName,
				TransitionTargetRelativeTransform,
				TransitionSettings,
				TransitionRevision,
				TransitionStrategy);
			if (!bTransformDriven)
			{
				UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not begin its hand socket transition; snapping to the target."), *GetNameSafe(Owner));
			}
		}
	}
	else if (!bSnapToTarget)
	{
		FTerPresentationTransitionContext Context;
		Context.Owner = Owner;
		Context.TransitionComponent = TransitionComponent;
		Context.TargetComponent = TransitionTargetComponent;
		Context.TargetSocketName = TransitionTargetSocketName;
		Context.TargetRelativeTransform = TransitionTargetRelativeTransform;
		Context.FromState = PreviousState;
		Context.ToState = PresentationState;
		if (PresentationState == ETerWeaponPresentationState::Action)
		{
			Context.ActionTag = ActionTag;
			Context.ActionSocketName = Entry->ActionSocketName;
		}
		const int32 GhostRunsBefore = Entry->GhostRuns.Num();
		bTransformDriven = StartTransitionEffects(*Entry, Context, PreviousTransform,
			bStowing ? nullptr : PreviousParent,
			bStowing ? NAME_None : PreviousSocketName, RealVisibility);

		Entry = FindEntry(EntrySerial);
		if (!Entry || Entry->OperationSerial != OperationSerial)
		{
			return false;
		}
		if (bStowing && Entry->GhostRuns.Num() > GhostRunsBefore)
		{
			Entry->StowedFromGhost = Entry->GhostRuns.Last().Ghost;
		}
	}
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return false;
	}
	if (!bTransformDriven)
	{
		TransitionComponent->SetRelativeTransform(TransitionTargetRelativeTransform);
		if (Entry->PresentationActor)
		{
			Entry->PresentationActor->GetTrailComponent()->RestartTrails();
		}
	}

	if (PresentationState == ETerWeaponPresentationState::Stowed && Entry->PresentationActor)
	{
		if (auto* Sheath = Entry->PresentationActor->FindComponentByClass<UTerChargedSheathComponent>()) Sheath->OnWeaponStowed();
	}
	Entry->PresentationState = PresentationState;
	RefreshStowedVisibility(*Entry);
	RefreshStowedAnchorMotion(*Entry);
	return true;
}

bool UTerWeaponPresentationComponent::StartTransitionEffects(
	FTerPresentedMeshEntry& InitialEntry,
	const FTerPresentationTransitionContext& BaseContext,
	const FTransform& GhostTransform,
	USceneComponent* GhostAnchor,
	const FName GhostAnchorSocketName,
	const float RealVisibility)
{
	using namespace TerWeaponPresentationComponentPrivate;

	const uint64 EntrySerial = InitialEntry.EntrySerial;
	const uint64 OperationSerial = InitialEntry.OperationSerial;
	auto CurrentEntry = [this, EntrySerial, OperationSerial]() -> FTerPresentedMeshEntry*
	{
		FTerPresentedMeshEntry* Entry = FindEntry(EntrySerial);
		return Entry && Entry->OperationSerial == OperationSerial ? Entry : nullptr;
	};
	auto ReturnUnstartedEffects = [this](
		const TArray<FEffectSnapshot, TInlineAllocator<4>>& Effects,
		const int32 FirstIndex)
	{
		for (int32 EffectIndex = FirstIndex; EffectIndex < Effects.Num(); ++EffectIndex)
		{
			const FEffectSnapshot& Snapshot = Effects[EffectIndex];
			if (IsValid(Snapshot.Effect) && Snapshot.Effect->ExecutionSerial == Snapshot.Serial)
			{
				ReturnEffect(Snapshot.Effect);
			}
		}
	};

	const TArray<TObjectPtr<UTerPresentationTransitionEffect>> Templates = InitialEntry.TransitionEffects;
	const bool bHasGhostUnit = Templates.ContainsByPredicate([](const UTerPresentationTransitionEffect* Template)
	{
		return Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Ghost;
	});

	// A weapon drawn out of a dissolved tail sheath leaves no visible ghost there (SetSheathVisibility).
	const float GhostVisibility = InitialEntry.bStowedHidden ? 0.0f :
		(InitialEntry.bSheathDissolveApplied ? FMath::Min(RealVisibility, SheathVisibility) : RealVisibility);
	if (bHasGhostUnit && GhostVisibility > UE_KINDA_SMALL_NUMBER)
	{
		ATerPresentationActor* Ghost = SpawnGhost(InitialEntry, GhostTransform, GhostAnchor, GhostAnchorSocketName);
		FTerPresentedMeshEntry* Entry = CurrentEntry();
		if (!Entry)
		{
			ReturnGhost(nullptr, Ghost);
			return false;
		}
		if (IsValid(Ghost))
		{
			FTerPresentationGhostRun Run;
			Run.Ghost = Ghost;
			Run.RunSerial = ++NextRunSerial;
			Run.bOnStowedAnchor = GhostAnchor && GhostAnchor == Entry->FloatingMotionComponent;
			TArray<FEffectSnapshot, TInlineAllocator<4>> Effects;
			for (const UTerPresentationTransitionEffect* Template : Templates)
			{
				if (Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Ghost)
				{
					if (UTerPresentationTransitionEffect* Effect = AcquireEffect(*Entry, Template))
					{
						Effects.Emplace(Effect, Effect->ExecutionSerial);
					}
				}
			}
			Entry->GhostRuns.Add(Run);

			FTerPresentationTransitionContext GhostContext = BaseContext;
			GhostContext.PresentationActor = Ghost;
			GatherTargetMeshes(Ghost, nullptr, GhostContext.Meshes);
			GhostContext.InitialVisibility = GhostVisibility;
			for (int32 EffectIndex = 0; EffectIndex < Effects.Num(); ++EffectIndex)
			{
				const FEffectSnapshot& Snapshot = Effects[EffectIndex];
				Entry = CurrentEntry();
				FTerPresentationGhostRun* CurrentRun = Entry
					? Entry->GhostRuns.FindByPredicate([&Run](const FTerPresentationGhostRun& Candidate)
					{
						return Candidate.RunSerial == Run.RunSerial;
					}) : nullptr;
				if (!CurrentRun || !IsValid(Ghost) || !IsValid(Snapshot.Effect) ||
					Snapshot.Effect->ExecutionSerial != Snapshot.Serial)
				{
					ReturnUnstartedEffects(Effects, EffectIndex);
					return false;
				}
				// Only started effects participate in reentrant stop/tick paths.
				CurrentRun->Effects.Add(Snapshot.Effect);
				const TGuardValue<int32> CallbackGuard(EffectCallbackDepth, EffectCallbackDepth + 1);
				Snapshot.Effect->StartEffect(GhostContext);
			}
		}
	}

	FTerPresentedMeshEntry* Entry = CurrentEntry();
	if (!Entry)
	{
		return false;
	}
	TArray<FEffectSnapshot, TInlineAllocator<4>> RealEffects;
	for (const UTerPresentationTransitionEffect* Template : Templates)
	{
		if (Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Real)
		{
			// Hidden weapons appear in the hand instead of flying in from an unused floating anchor.
			if (Entry->bStowedHidden && BaseContext.ToState == ETerWeaponPresentationState::Action && Template->DrivesRealTransform())
			{
				continue;
			}
			if (UTerPresentationTransitionEffect* Effect = AcquireEffect(*Entry, Template))
			{
				RealEffects.Emplace(Effect, Effect->ExecutionSerial);
			}
		}
	}

	FTerPresentationTransitionContext RealContext = BaseContext;
	RealContext.PresentationActor = Entry->PresentationActor;
	GatherTargetMeshes(Entry->PresentationActor, Entry->MeshComponent, RealContext.Meshes);
	RealContext.InitialVisibility = 0.0f;
	bool bTransformDriven = false;
	for (int32 EffectIndex = 0; EffectIndex < RealEffects.Num(); ++EffectIndex)
	{
		const FEffectSnapshot& Snapshot = RealEffects[EffectIndex];
		Entry = CurrentEntry();
		if (!Entry || !IsValid(Snapshot.Effect) || Snapshot.Effect->ExecutionSerial != Snapshot.Serial)
		{
			ReturnUnstartedEffects(RealEffects, EffectIndex);
			return false;
		}
		Entry->ActiveRealEffects.Add(Snapshot.Effect);
		const TGuardValue<int32> CallbackGuard(EffectCallbackDepth, EffectCallbackDepth + 1);
		Snapshot.Effect->StartEffect(RealContext);
		bTransformDriven |= Snapshot.Effect->DrivesRealTransform();
	}

	UpdateTransitionEffectTick();
	return bTransformDriven;
}

ATerPresentationActor* UTerWeaponPresentationComponent::SpawnGhost(
	FTerPresentedMeshEntry& Entry,
	const FTransform& GhostTransform,
	USceneComponent* AnchorComponent,
	const FName AnchorSocketName) const
{
	const ATerPresentationActor* Source = Entry.PresentationActor;
	UWorld* World = GetWorld();
	if (!IsValid(Source) || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = GetOwner();
	SpawnParameters.Instigator = GetOwner() ? GetOwner()->GetInstigator() : nullptr;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.ObjectFlags |= RF_Transient;
	ATerPresentationActor* Ghost = nullptr;
	FTerPresentationIdleGhost Idle;
	while (EffectCallbackDepth == 0 && !Entry.IdleGhosts.IsEmpty() && !IsValid(Ghost))
	{
		Idle = Entry.IdleGhosts.Pop(EAllowShrinking::No);
		Ghost = Idle.Ghost;
	}
	if (!IsValid(Ghost))
	{
		Ghost = World->SpawnActor<ATerPresentationActor>(Source->GetClass(), GhostTransform, SpawnParameters);
	}
	if (!IsValid(Ghost))
	{
		return nullptr;
	}

	// The ghost is only a picture of the weapon: no collision, smear, or attack trace ever uses it.
	Ghost->SetOwner(GetOwner());
	Ghost->SetInstigator(SpawnParameters.Instigator);
	Ghost->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Ghost->SetActorTransform(GhostTransform);
	Ghost->SetActorHiddenInGame(false);
	if (Idle.Ghost == Ghost)
	{
		Ghost->SetActorTickEnabled(Idle.bActorTickEnabled);
		for (const TWeakObjectPtr<UActorComponent>& WeakComponent : Idle.TickingComponents)
		{
			if (UActorComponent* Component = WeakComponent.Get())
			{
				Component->SetComponentTickEnabled(true);
			}
		}
	}
	Ghost->SetActorEnableCollision(false);
	if (const auto* Sheath = Source->FindComponentByClass<UTerChargedSheathComponent>()) Sheath->HideGhostSheath(Ghost);
	UStaticMeshComponent* SourceMesh = Source->GetMeshComponent();
	UStaticMeshComponent* GhostMesh = Ghost->GetMeshComponent();
	if (GhostMesh)
	{
		GhostMesh->SetVisibility(true);
		GhostMesh->SetHiddenInGame(false);
		GhostMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (SourceMesh && GhostMesh && GhostMesh->GetStaticMesh() != SourceMesh->GetStaticMesh())
	{
		GhostMesh->SetStaticMesh(SourceMesh->GetStaticMesh());
	}
	if (AnchorComponent)
	{
		Ghost->AttachToComponent(AnchorComponent, FAttachmentTransformRules::KeepWorldTransform, AnchorSocketName);
	}
	return Ghost;
}

void UTerWeaponPresentationComponent::ReturnGhost(UMeshComponent* EntryMesh, ATerPresentationActor* Ghost)
{
	if (!IsValid(Ghost))
	{
		return;
	}
	for (const auto& Pair : PresentedMeshes)
	{
		if (Pair.Value.IdleGhosts.ContainsByPredicate([Ghost](const FTerPresentationIdleGhost& Candidate)
			{
				return Candidate.Ghost == Ghost;
			}))
		{
			return;
		}
	}

	FTerPresentationIdleGhost Idle;
	Idle.Ghost = Ghost;
	Idle.bActorTickEnabled = Ghost->IsActorTickEnabled();
	Ghost->SetActorHiddenInGame(true);
	Ghost->SetActorTickEnabled(false);
	const TInlineComponentArray<UActorComponent*> Components(Ghost);
	for (UActorComponent* Component : Components)
	{
		if (Component->IsComponentTickEnabled())
		{
			Idle.TickingComponents.Add(Component);
		}
		Component->SetComponentTickEnabled(false);
	}
	Ghost->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	for (auto& Pair : PresentedMeshes)
	{
		FTerPresentedMeshEntry& Entry = Pair.Value;
		if (Entry.MeshComponent == EntryMesh && !Entry.bRemoving)
		{
			Entry.IdleGhosts.RemoveAll([](const FTerPresentationIdleGhost& Candidate)
			{
				return !IsValid(Candidate.Ghost);
			});
			if (Entry.StowedFromGhost == Ghost)
			{
				Entry.StowedFromGhost.Reset();
			}
			if (Entry.IdleGhosts.Num() < MaxIdleGhosts)
			{
				Entry.IdleGhosts.Add(MoveTemp(Idle));
				return;
			}
			break;
		}
	}
	Ghost->Destroy();
}

UTerPresentationTransitionEffect* UTerWeaponPresentationComponent::AcquireEffect(
	FTerPresentedMeshEntry& Entry, const UTerPresentationTransitionEffect* Template)
{
	// Only the exact native implementations have a verified restart contract. BP subclasses keep duplication.
	const bool bReusable = Template->GetClass() == UTerPresentationTransitionEffect_Dissolve::StaticClass() ||
		Template->GetClass() == UTerPresentationTransitionEffect_Move::StaticClass();
	FTerPresentationEffectPool* Pool = nullptr;
	if (bReusable)
	{
		Pool = Entry.EffectPools.FindByPredicate([Template](const FTerPresentationEffectPool& Candidate)
		{
			return Candidate.Template == Template;
		});
		if (!Pool)
		{
			Pool = &Entry.EffectPools.AddDefaulted_GetRef();
			Pool->Template = const_cast<UTerPresentationTransitionEffect*>(Template);
		}
	}
	UTerPresentationTransitionEffect* Effect = nullptr;
	if (Pool && EffectCallbackDepth == 0)
	{
		while (!Pool->IdleEffects.IsEmpty() && !IsValid(Effect))
		{
			Effect = Pool->IdleEffects.Pop(EAllowShrinking::No);
		}
	}
	if (!Effect)
	{
		Effect = DuplicateObject<UTerPresentationTransitionEffect>(Template, this);
		if (Effect && Pool)
		{
			Pool->Instances.Add(Effect);
		}
	}
	if (Effect)
	{
		Effect->ExecutionSerial = ++NextRunSerial;
	}
	return Effect;
}

void UTerWeaponPresentationComponent::StopAndReturnEffect(
	UTerPresentationTransitionEffect* Effect, const ETerPresentationEffectStopReason Reason)
{
	if (!IsValid(Effect))
	{
		return;
	}
	const TStrongObjectPtr<UTerPresentationTransitionEffect> KeepAlive(Effect);
	const uint64 Serial = Effect->ExecutionSerial;
	const TGuardValue<int32> CallbackGuard(EffectCallbackDepth, EffectCallbackDepth + 1);
	Effect->StopEffect(Reason);
	if (Effect->ExecutionSerial != Serial)
	{
		return;
	}
	ReturnEffect(Effect);
}

void UTerWeaponPresentationComponent::ReturnEffect(UTerPresentationTransitionEffect* Effect)
{
	// An earlier effect callback may remove/replace an entry, so find ownership again.
	for (auto& Pair : PresentedMeshes)
	{
		for (FTerPresentationEffectPool& Pool : Pair.Value.EffectPools)
		{
			if (Pool.Instances.Contains(Effect))
			{
				if (!Pair.Value.bRemoving && Pool.IdleEffects.Num() < MaxIdleEffectsPerTemplate)
				{
					Pool.IdleEffects.AddUnique(Effect);
				}
				else
				{
					Pool.Instances.RemoveSingle(Effect);
				}
				return;
			}
		}
	}
}

void UTerWeaponPresentationComponent::ClearPools(FTerPresentedMeshEntry& Entry)
{
	TArray<FTerPresentationIdleGhost> Ghosts = MoveTemp(Entry.IdleGhosts);
	Entry.IdleGhosts.Reset();
	Entry.EffectPools.Reset();
	for (const FTerPresentationIdleGhost& Idle : Ghosts)
	{
		ATerPresentationActor* Ghost = Idle.Ghost;
		if (IsValid(Ghost))
		{
			Ghost->Destroy();
		}
	}
}

FTerPresentedMeshEntry* UTerWeaponPresentationComponent::FindEntry(const uint64 EntrySerial)
{
	for (auto& Pair : PresentedMeshes)
	{
		if (Pair.Value.EntrySerial == EntrySerial && !Pair.Value.bRemoving)
		{
			return &Pair.Value;
		}
	}
	return nullptr;
}

float UTerWeaponPresentationComponent::GetRealVisibility(const FTerPresentedMeshEntry& Entry) const
{
	float RealVisibility = 1.0f;
	for (const UTerPresentationTransitionEffect* Effect : Entry.ActiveRealEffects)
	{
		if (Effect)
		{
			RealVisibility = FMath::Min(RealVisibility, Effect->GetTargetVisibility());
		}
	}
	return RealVisibility;
}

void UTerWeaponPresentationComponent::HandleFollowTeleported(
	const FTransform& FromTransform,
	const FTransform& ToTransform,
	const FTerEquipmentSlot EquipmentSlot)
{
	FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	UTerTransformTransitionComponent* TransitionComponent = Entry ? Entry->TransitionComponent.Get() : nullptr;
	if (Entry && Entry->PresentationActor)
	{
		Entry->PresentationActor->GetTrailComponent()->RestartTrails();
	}
	if (!Entry || Entry->bRemoving || Entry->bStowedHidden || !TransitionComponent || Entry->PresentationState != ETerWeaponPresentationState::Stowed ||
		TransitionComponent->GetAttachParent() != Entry->FloatingMotionComponent)
	{
		return;
	}
	UE_LOG(LogTer, Log, TEXT("Weapon presentation on '%s' replays the %s weapon's transition effects after its Stowed jump."),
		*GetNameSafe(GetOwner()), *EquipmentSlot.ToString());

	// Follow carried the weapon rigidly, so its old pose is its current offset from Follow applied to Follow's old pose.
	const FTransform PreviousTransitionTransform = TransitionComponent->GetComponentTransform().GetRelativeTransform(ToTransform) * FromTransform;
	const FTransform PreviousTransform = Entry->PresentationActor
		? Entry->PresentationActor->GetActorTransform().GetRelativeTransform(ToTransform) * FromTransform
		: PreviousTransitionTransform;
	const float RealVisibility = GetRealVisibility(*Entry);
	const uint64 EntrySerial = Entry->EntrySerial;
	const uint64 OperationSerial = ++NextRunSerial;
	Entry->OperationSerial = OperationSerial;
	StopRealEffects(*Entry, ETerPresentationEffectStopReason::Superseded);
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return;
	}
	TransitionComponent->CancelTransition();
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return;
	}

	FTerPresentationTransitionContext Context;
	Context.Owner = GetOwner();
	Context.TransitionComponent = TransitionComponent;
	Context.TargetComponent = Entry->FloatingMotionComponent;
	Context.TargetRelativeTransform = FTransform::Identity;
	Context.FromState = ETerWeaponPresentationState::Stowed;
	Context.ToState = ETerWeaponPresentationState::Stowed;
	Context.Reason = ETerPresentationTransitionReason::Reposition;

	// A unit that carries the weapon starts from the old place; the ghost is left there, not attached to anything.
	const bool bCarried = Entry->TransitionEffects.ContainsByPredicate([](const UTerPresentationTransitionEffect* Template)
	{
		return Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Real && Template->DrivesRealTransform();
	});
	if (bCarried)
	{
		TransitionComponent->SetWorldTransform(PreviousTransitionTransform);
	}
	const bool bTransformDriven = StartTransitionEffects(*Entry, Context, PreviousTransform, nullptr, NAME_None, RealVisibility);
	Entry = FindEntry(EntrySerial);
	if (!Entry || Entry->OperationSerial != OperationSerial)
	{
		return;
	}
	if (!bTransformDriven)
	{
		TransitionComponent->SetRelativeTransform(FTransform::Identity);
	}
	RefreshStowedAnchorMotion(*Entry);
}

void UTerWeaponPresentationComponent::StopRealEffects(
	FTerPresentedMeshEntry& Entry,
	const ETerPresentationEffectStopReason Reason,
	const bool bCarryingOnly)
{
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> Effects = MoveTemp(Entry.ActiveRealEffects);
	Entry.ActiveRealEffects.Reset();
	if (bCarryingOnly)
	{
		auto KeepsRunning = [](const UTerPresentationTransitionEffect* Effect)
		{
			return IsValid(Effect) && !Effect->DrivesRealTransform();
		};
		Entry.ActiveRealEffects = Effects.FilterByPredicate(KeepsRunning);
		Effects.RemoveAll(KeepsRunning);
	}
	TArray<TStrongObjectPtr<UTerPresentationTransitionEffect>> KeepAlive;
	for (UTerPresentationTransitionEffect* Effect : Effects)
	{
		KeepAlive.Emplace(Effect);
	}
	for (UTerPresentationTransitionEffect* Effect : Effects)
	{
		if (IsValid(Effect))
		{
			StopAndReturnEffect(Effect, Reason);
		}
	}
}

void UTerWeaponPresentationComponent::StopGhostRuns(
	FTerPresentedMeshEntry& Entry,
	const ETerPresentationEffectStopReason Reason)
{
	UMeshComponent* EntryMesh = Entry.MeshComponent;
	TArray<FTerPresentationGhostRun> Runs = MoveTemp(Entry.GhostRuns);
	Entry.GhostRuns.Reset();
	TArray<TStrongObjectPtr<UTerPresentationTransitionEffect>> KeepEffectsAlive;
	TArray<TStrongObjectPtr<ATerPresentationActor>> KeepGhostsAlive;
	for (const FTerPresentationGhostRun& Run : Runs)
	{
		KeepGhostsAlive.Emplace(Run.Ghost.Get());
		for (UTerPresentationTransitionEffect* Effect : Run.Effects)
		{
			KeepEffectsAlive.Emplace(Effect);
		}
	}
	for (FTerPresentationGhostRun& Run : Runs)
	{
		for (UTerPresentationTransitionEffect* Effect : Run.Effects)
		{
			if (IsValid(Effect))
			{
				StopAndReturnEffect(Effect, Reason);
			}
		}
		ReturnGhost(EntryMesh, Run.Ghost);
	}
}

bool UTerWeaponPresentationComponent::TakeBackRecentStow(FTerPresentedMeshEntry& Entry)
{
	const UWorld* World = GetWorld();
	UTerTransformTransitionComponent* TransitionComponent = Entry.TransitionComponent;
	if (!World || !TransitionComponent || Entry.StowedFromTime < 0.0 ||
		World->GetTimeSeconds() - Entry.StowedFromTime > StowTakeBackSeconds)
	{
		return false;
	}

	// Everything is taken off the entry before any unit runs, since units may run Blueprint code.
	const uint64 EntrySerial = Entry.EntrySerial;
	const uint64 OperationSerial = Entry.OperationSerial;
	UMeshComponent* EntryMesh = Entry.MeshComponent;
	const FTransform HandTransform = Entry.StowedFromTransform;
	ATerPresentationActor* Ghost = Entry.StowedFromGhost.Get();
	Entry.StowedFromTime = -1.0;
	Entry.StowedFromGhost.Reset();
	FTerPresentationGhostRun GhostRun;
	const int32 RunIndex = Ghost
		? Entry.GhostRuns.IndexOfByPredicate([Ghost](const FTerPresentationGhostRun& Run)
		{
			return Run.Ghost == Ghost;
		})
		: INDEX_NONE;
	if (RunIndex != INDEX_NONE)
	{
		GhostRun = Entry.GhostRuns[RunIndex];
		Entry.GhostRuns.RemoveAt(RunIndex);
	}

	const TStrongObjectPtr<ATerPresentationActor> KeepGhostAlive(GhostRun.Ghost.Get());
	TArray<TStrongObjectPtr<UTerPresentationTransitionEffect>> KeepEffectsAlive;
	for (UTerPresentationTransitionEffect* Effect : GhostRun.Effects)
	{
		KeepEffectsAlive.Emplace(Effect);
	}
	StopRealEffects(Entry, ETerPresentationEffectStopReason::Superseded);
	for (UTerPresentationTransitionEffect* Effect : GhostRun.Effects)
	{
		if (IsValid(Effect))
		{
			StopAndReturnEffect(Effect, ETerPresentationEffectStopReason::Removed);
		}
	}
	ReturnGhost(EntryMesh, GhostRun.Ghost);
	const FTerPresentedMeshEntry* CurrentEntry = FindEntry(EntrySerial);
	if (!CurrentEntry || CurrentEntry->OperationSerial != OperationSerial || !IsValid(TransitionComponent))
	{
		return false;
	}
	TransitionComponent->CancelTransition();
	TransitionComponent->SetWorldTransform(HandTransform);
	return true;
}

void UTerWeaponPresentationComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	TArray<FTerEquipmentSlot, TInlineAllocator<4>> EquipmentSlots;
	PresentedMeshes.GetKeys(EquipmentSlots);
	for (const FTerEquipmentSlot EquipmentSlot : EquipmentSlots)
	{
		TickTransitionEffects(EquipmentSlot, DeltaTime);
	}
	UpdateTransitionEffectTick();
}

void UTerWeaponPresentationComponent::TickTransitionEffects(const FTerEquipmentSlot EquipmentSlot, const float DeltaTime)
{
	using namespace TerWeaponPresentationComponentPrivate;

	FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry || Entry->bRemoving)
	{
		return;
	}
	const uint64 EntrySerial = Entry->EntrySerial;
	bool bAnchorUseChanged = false;
	TArray<FEffectSnapshot, TInlineAllocator<4>> RealEffects;
	for (UTerPresentationTransitionEffect* Effect : Entry->ActiveRealEffects)
	{
		if (IsValid(Effect))
		{
			RealEffects.Emplace(Effect, Effect->ExecutionSerial);
		}
	}
	for (const FEffectSnapshot& Snapshot : RealEffects)
	{
		UTerPresentationTransitionEffect* Effect = Snapshot.Effect;
		Entry = FindEntry(EntrySerial);
		if (!Entry || !IsValid(Effect) || Effect->ExecutionSerial != Snapshot.Serial ||
			!Entry->ActiveRealEffects.Contains(Effect))
		{
			continue;
		}
		const TGuardValue<int32> CallbackGuard(EffectCallbackDepth, EffectCallbackDepth + 1);
		if (Effect->TickEffect(DeltaTime))
		{
			Entry = FindEntry(EntrySerial);
			if (Entry && Effect->ExecutionSerial == Snapshot.Serial && Entry->ActiveRealEffects.RemoveSingle(Effect) > 0)
			{
				bAnchorUseChanged |= Effect->DrivesRealTransform();
				StopAndReturnEffect(Effect, ETerPresentationEffectStopReason::Completed);
			}
		}
	}

	Entry = FindEntry(EntrySerial);
	if (!Entry)
	{
		return;
	}
	TArray<TPair<ATerPresentationActor*, uint64>, TInlineAllocator<4>> Ghosts;
	for (const FTerPresentationGhostRun& Run : Entry->GhostRuns)
	{
		Ghosts.Emplace(Run.Ghost, Run.RunSerial);
	}
	for (const auto& GhostSnapshot : Ghosts)
	{
		ATerPresentationActor* Ghost = GhostSnapshot.Key;
		auto FindRun = [this, EntrySerial, &GhostSnapshot]() -> FTerPresentationGhostRun*
		{
			FTerPresentedMeshEntry* CurrentEntry = FindEntry(EntrySerial);
			return CurrentEntry
				? CurrentEntry->GhostRuns.FindByPredicate([&GhostSnapshot](const FTerPresentationGhostRun& Candidate)
				{
					return Candidate.Ghost == GhostSnapshot.Key && Candidate.RunSerial == GhostSnapshot.Value;
				}) : nullptr;
		};
		FTerPresentationGhostRun* Run = FindRun();
		if (!Run)
		{
			continue;
		}
		TArray<FEffectSnapshot, TInlineAllocator<4>> GhostEffects;
		for (UTerPresentationTransitionEffect* Effect : Run->Effects)
		{
			if (IsValid(Effect))
			{
				GhostEffects.Emplace(Effect, Effect->ExecutionSerial);
			}
		}
		for (const FEffectSnapshot& Snapshot : GhostEffects)
		{
			UTerPresentationTransitionEffect* Effect = Snapshot.Effect;
			Run = FindRun();
			if (!Run || !IsValid(Effect) || Effect->ExecutionSerial != Snapshot.Serial || !Run->Effects.Contains(Effect))
			{
				continue;
			}
			const TGuardValue<int32> CallbackGuard(EffectCallbackDepth, EffectCallbackDepth + 1);
			const bool bGhostAlive = IsValid(Ghost);
			if (!bGhostAlive || Effect->TickEffect(DeltaTime))
			{
				Run = FindRun();
				if (Run && Effect->ExecutionSerial == Snapshot.Serial && Run->Effects.RemoveSingle(Effect) > 0)
				{
					StopAndReturnEffect(Effect, bGhostAlive
						? ETerPresentationEffectStopReason::Completed : ETerPresentationEffectStopReason::Removed);
				}
			}
		}
		Run = FindRun();
		if (Run && Run->Effects.IsEmpty())
		{
			Entry = FindEntry(EntrySerial);
			UMeshComponent* EntryMesh = Entry->MeshComponent;
			Entry->GhostRuns.RemoveAll([&GhostSnapshot](const FTerPresentationGhostRun& Candidate)
			{
				return Candidate.RunSerial == GhostSnapshot.Value;
			});
			ReturnGhost(EntryMesh, Ghost);
			bAnchorUseChanged = true;
		}
	}
	if (bAnchorUseChanged)
	{
		if (FTerPresentedMeshEntry* CurrentEntry = FindEntry(EntrySerial))
		{
			RefreshStowedAnchorMotion(*CurrentEntry);
		}
	}
}

void UTerWeaponPresentationComponent::SeatOnSheath(FTerPresentedMeshEntry& Entry, USceneComponent* SheathAnchor) const
{
	// Floating hangs straight off the anchor, whose frame is the weapon frame (the sheath places the blade); the item's
	// stowed transform is for the floating spot and is not used. Follow is parked: its target would fall back to the root.
	Entry.bSheathed = true;
	Entry.FollowComponent->SetFollowEnabled(false);
	Entry.FollowComponent->SetAvoidanceActive(false);
	Entry.FloatingMotionComponent->SetFloatingMotionEnabled(false);
	Entry.FloatingMotionComponent->AttachToComponent(SheathAnchor, FAttachmentTransformRules::KeepRelativeTransform);
	Entry.FloatingMotionComponent->SetRelativeTransform(FTransform::Identity);
	FTerFloatingMotionSettings Still = Entry.FloatingMotionSettings;
	Still.Amplitude = 0.0f;
	Entry.FloatingMotionComponent->ConfigureFloatingMotion(Still);
}

bool UTerWeaponPresentationComponent::ReturnToFloatingAnchor(FTerPresentedMeshEntry& Entry, const bool bSnap) const
{
	AActor* Owner = GetOwner();
	USkeletalMeshComponent* AttachMesh = TerPresentationMesh::FindWithSocket(Owner, Entry.StowedTargetSocketName);
	USceneComponent* StowedTargetComponent = AttachMesh ? AttachMesh : (Owner ? Owner->GetRootComponent() : nullptr);
	Entry.bSheathed = false;
	if (!Entry.FollowComponent->ConfigureFollow(
		StowedTargetComponent,
		Entry.StowedTargetSocketName,
		Entry.StowedTargetTransform,
		Entry.FollowSettings) ||
		(bSnap && !Entry.FollowComponent->SnapToTarget()))
	{
		return false;
	}
	Entry.FloatingMotionComponent->AttachToComponent(Entry.FollowComponent, FAttachmentTransformRules::KeepRelativeTransform);
	Entry.FloatingMotionComponent->SetRelativeTransform(FTransform::Identity);
	Entry.FloatingMotionComponent->ConfigureFloatingMotion(Entry.FloatingMotionSettings);
	return true;
}

bool UTerWeaponPresentationComponent::IsSeatedOnSheath(const FTerPresentedMeshEntry& Entry) const
{
	return Entry.bSheathed && !Entry.bRemoving && Entry.PresentationState == ETerWeaponPresentationState::Stowed &&
		Entry.TransitionComponent && Entry.FloatingMotionComponent &&
		Entry.TransitionComponent->GetAttachParent() == Entry.FloatingMotionComponent;
}

void UTerWeaponPresentationComponent::ApplySheathDissolve(FTerPresentedMeshEntry& Entry, const float Visibility) const
{
	using namespace TerWeaponPresentationComponentPrivate;
	const UTerPresentationTransitionEffect_Dissolve* Dissolve = FindRealDissolve(Entry.TransitionEffects);
	if (!Dissolve)
	{
		if (Visibility < 1.0f && !Entry.bSheathDissolveApplied)
		{
			UE_LOG(LogTer, Warning, TEXT("Weapon presentation on '%s': '%s' has no Real Dissolve effect; it stays visible on a dissolved tail sheath."),
				*GetNameSafe(GetOwner()), *GetNameSafe(Entry.PresentationActor));
		}
		return;
	}
	TArray<TObjectPtr<UMeshComponent>> Meshes;
	GatherTargetMeshes(Entry.PresentationActor, Entry.MeshComponent, Meshes);
	const float Value = FMath::Lerp(Dissolve->HiddenValue, Dissolve->VisibleValue, FMath::Clamp(Visibility, 0.0f, 1.0f));
	for (UMeshComponent* Mesh : Meshes)
	{
		if (!Mesh)
		{
			continue;
		}
		// Same direction parameter as the weapon's own dissolve (set when the sheath dissolve starts on this weapon).
		if (!Entry.bSheathDissolveApplied && !Dissolve->DirectionParameterName.IsNone())
		{
			if (Dissolve->DirectionParameterType == ETerDissolveDirectionParameterType::Scalar)
			{
				Mesh->SetScalarParameterValueOnMaterials(Dissolve->DirectionParameterName, Dissolve->DirectionScalarValue);
			}
			else
			{
				const FLinearColor& Direction = Dissolve->DirectionVectorValue;
				Mesh->SetVectorParameterValueOnMaterials(Dissolve->DirectionParameterName, FVector(Direction.R, Direction.G, Direction.B));
			}
		}
		Mesh->SetScalarParameterValueOnMaterials(Dissolve->ParameterName, Value);
	}
}

void UTerWeaponPresentationComponent::SetSheathVisibility(const float Visibility)
{
	SheathVisibility = FMath::Clamp(Visibility, 0.0f, 1.0f);
	for (TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
	{
		FTerPresentedMeshEntry& Entry = Pair.Value;
		if (Entry.bRemoving)
		{
			continue;
		}
		if (IsSeatedOnSheath(Entry))
		{
			// Composite with the weapon's own running dissolve; at 1 write the weapon's own value once and hand back.
			if (SheathVisibility < 1.0f || Entry.bSheathDissolveApplied)
			{
				ApplySheathDissolve(Entry, FMath::Min(GetRealVisibility(Entry), SheathVisibility));
				Entry.bSheathDissolveApplied = SheathVisibility < 1.0f;
			}
		}
		else if (Entry.bSheathDissolveApplied)
		{
			// Left the sheath while dissolved (drawn, snapped, returned to floating): restore its own value.
			ApplySheathDissolve(Entry, GetRealVisibility(Entry));
			Entry.bSheathDissolveApplied = false;
		}
	}
}

const UTerPresentationTransitionEffect_Dissolve* UTerWeaponPresentationComponent::FindSheathDissolveTemplate() const
{
	using namespace TerWeaponPresentationComponentPrivate;
	const UTerPresentationTransitionEffect_Dissolve* Fallback = nullptr;
	for (const TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
	{
		const UTerPresentationTransitionEffect_Dissolve* Dissolve = Pair.Value.bRemoving ? nullptr : FindRealDissolve(Pair.Value.TransitionEffects);
		if (!Dissolve)
		{
			continue;
		}
		if (Pair.Value.bSheathed)
		{
			return Dissolve;
		}
		Fallback = Fallback ? Fallback : Dissolve;
	}
	return Fallback;
}

bool UTerWeaponPresentationComponent::GetSheathDissolveTimes(float& OutShortest, float& OutLongest) const
{
	using namespace TerWeaponPresentationComponentPrivate;
	bool bFound = false;
	for (const TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
	{
		const UTerPresentationTransitionEffect_Dissolve* Dissolve = Pair.Value.bRemoving || !Pair.Value.bSheathed ? nullptr
			: FindRealDissolve(Pair.Value.TransitionEffects);
		if (!Dissolve)
		{
			continue;
		}
		OutShortest = bFound ? FMath::Min(OutShortest, Dissolve->Duration) : Dissolve->Duration;
		OutLongest = bFound ? FMath::Max(OutLongest, Dissolve->Duration) : Dissolve->Duration;
		bFound = true;
	}
	return bFound;
}

USceneComponent* UTerWeaponPresentationComponent::FindStowAnchor(const AActor* Owner, const FName StowedTargetSocketName)
{
	if (UTerWingMountComponent::GetWeaponStowMode(Owner) != ETerWingWeaponStowMode::WingMount)
	{
		return nullptr;
	}
	if (USceneComponent* WingAnchor = UTerWingMountComponent::FindAnchor(Owner, StowedTargetSocketName))
	{
		return WingAnchor;
	}
	return UTerTailSheathComponent::FindAnchor(Owner, StowedTargetSocketName);
}

bool UTerWeaponPresentationComponent::IsStowedTargetDrawn(const FName StowedTargetSocketName) const
{
	for (const TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
	{
		const FTerPresentedMeshEntry& Entry = Pair.Value;
		if (!Entry.bRemoving && Entry.StowedTargetSocketName == StowedTargetSocketName &&
			Entry.PresentationState == ETerWeaponPresentationState::Action)
		{
			return true;
		}
	}
	return false;
}

void UTerWeaponPresentationComponent::RefreshStowedTargets()
{
	const AActor* Owner = GetOwner();
	for (TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
	{
		FTerPresentedMeshEntry& Entry = Pair.Value;
		if (Entry.bRemoving || !Entry.FollowComponent || !Entry.FloatingMotionComponent)
		{
			continue;
		}
		USceneComponent* SheathAnchor = FindStowAnchor(Owner, Entry.StowedTargetSocketName);
		if (SheathAnchor && (!Entry.bSheathed || Entry.FloatingMotionComponent->GetAttachParent() != SheathAnchor))
		{
			SeatOnSheath(Entry, SheathAnchor);
		}
		else if (!SheathAnchor && (Entry.bSheathed || Entry.bStowedHidden))
		{
			// Leaving a seat or hidden mode starts at the current floating spot.
			ReturnToFloatingAnchor(Entry, true);
		}
		// Transitions in flight target FloatingMotionComponent, so moving its parent also redirects them.
		RefreshStowedVisibility(Entry);
		RefreshStowedAnchorMotion(Entry);
	}
}

void UTerWeaponPresentationComponent::RefreshStowedVisibility(FTerPresentedMeshEntry& Entry) const
{
	const bool bHidden = Entry.PresentationState == ETerWeaponPresentationState::Stowed &&
		UTerWingMountComponent::GetWeaponStowMode(GetOwner()) == ETerWingWeaponStowMode::Hidden;
	if (Entry.bStowedHidden == bHidden)
	{
		return;
	}
	Entry.bStowedHidden = bHidden;
	if (Entry.PresentationActor)
	{
		Entry.PresentationActor->SetActorHiddenInGame(bHidden);
	}
	if (Entry.MeshComponent)
	{
		Entry.MeshComponent->SetHiddenInGame(bHidden);
	}
}

void UTerWeaponPresentationComponent::RefreshStowedAnchorMotion(FTerPresentedMeshEntry& Entry) const
{
	if (Entry.bSheathed)
	{
		if (Entry.FollowComponent)
		{
			Entry.FollowComponent->SetFollowEnabled(false);
			Entry.FollowComponent->SetAvoidanceActive(false);
		}
		if (Entry.FloatingMotionComponent)
		{
			Entry.FloatingMotionComponent->SetFloatingMotionEnabled(false);
		}
		return;
	}
	const bool bStowed = Entry.PresentationState == ETerWeaponPresentationState::Stowed;
	const bool bAnchorInUse = (bStowed && !Entry.bStowedHidden) ||
		Entry.GhostRuns.ContainsByPredicate([](const FTerPresentationGhostRun& Run) { return Run.bOnStowedAnchor; });
	const bool bCarried = Entry.ActiveRealEffects.ContainsByPredicate([](const UTerPresentationTransitionEffect* Effect)
	{
		return Effect && Effect->DrivesRealTransform();
	});
	if (Entry.FollowComponent)
	{
		Entry.FollowComponent->SetFollowEnabled(bAnchorInUse);
		Entry.FollowComponent->SetAvoidanceActive(bStowed && !Entry.bStowedHidden && !bCarried);
	}
	if (Entry.FloatingMotionComponent)
	{
		Entry.FloatingMotionComponent->SetFloatingMotionEnabled(bAnchorInUse);
	}
}

void UTerWeaponPresentationComponent::UpdateTransitionEffectTick()
{
	bool bEffectsActive = false;
	for (const TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
	{
		if (!Pair.Value.ActiveRealEffects.IsEmpty() || !Pair.Value.GhostRuns.IsEmpty())
		{
			bEffectsActive = true;
			break;
		}
	}
	SetComponentTickEnabled(bEffectsActive);
}

bool UTerWeaponPresentationComponent::GetActionAttachmentTransform(const USceneComponent* Attachment, FTransform& OutTransform) const
{
	const FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(ActionEquipmentSlot);
	if (!Entry || Entry->PresentationState != ETerWeaponPresentationState::Action || Entry->TransitionComponent.Get() != Attachment)
	{
		return false;
	}
	OutTransform = Entry->ActiveActionRelativeTransform;
	return true;
}

void UTerWeaponPresentationComponent::SyncAttackTraceWeaponMesh() const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (UTerPlayerAttackComponent* AttackTraceComponent = Owner->FindComponentByClass<UTerPlayerAttackComponent>())
	{
		UMeshComponent* ActionMesh = ActionEquipmentSlot.IsValid()
			? GetPresentedMesh(ActionEquipmentSlot)
			: nullptr;
		AttackTraceComponent->SetWeaponMesh(ActionMesh);
		for (const TPair<FTerEquipmentSlot, FTerPresentedMeshEntry>& Pair : PresentedMeshes)
		{
			ATerPresentationActor* Weapon = Pair.Value.PresentationActor;
			if (UTerWeaponScarComponent* Scar = Weapon ? Weapon->FindComponentByClass<UTerWeaponScarComponent>() : nullptr)
			{
				Scar->SetAttackTrace(ActionMesh && Pair.Value.MeshComponent == ActionMesh ? AttackTraceComponent : nullptr);
			}
		}
	}
}

void UTerWeaponPresentationComponent::RemovePresentedMesh(const FTerEquipmentSlot EquipmentSlot)
{
	FTerPresentedMeshEntry* RemovingEntry = PresentedMeshes.Find(EquipmentSlot);
	if (RemovingEntry && RemovingEntry->bRemoving)
	{
		return;
	}
	if (RemovingEntry)
	{
		RemovingEntry->bRemoving = true;
	}
	if (FTerPresentedMeshEntry* EffectEntry = PresentedMeshes.Find(EquipmentSlot))
	{
		StopRealEffects(*EffectEntry, ETerPresentationEffectStopReason::Removed);
	}
	if (FTerPresentedMeshEntry* EffectEntry = PresentedMeshes.Find(EquipmentSlot))
	{
		StopGhostRuns(*EffectEntry, ETerPresentationEffectStopReason::Removed);
	}

	if (FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot))
	{
		ATerPresentationActor* PresentationActor = Entry->PresentationActor;
		UMeshComponent* MeshComponent = Entry->MeshComponent;
		UTerTransformFollowComponent* FollowComponent = Entry->FollowComponent;
		UTerFloatingMotionComponent* FloatingMotionComponent = Entry->FloatingMotionComponent;
		UTerTransformTransitionComponent* TransitionComponent = Entry->TransitionComponent;
		const bool bWasAction = Entry->PresentationState == ETerWeaponPresentationState::Action;
		Entry->PresentationState = ETerWeaponPresentationState::Stowed;
		ClearPools(*Entry);
		if (bWasAction)
		{
			if (ActionEquipmentSlot == EquipmentSlot)
			{
				ActionEquipmentSlot = FTerEquipmentSlot();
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

		if (IsValid(PresentationActor))
		{
			SmearNotifyRequests.RemoveAll([PresentationActor](const FTerWeaponSmearNotifyRequest& Request)
			{
				return Request.PresentationActor.Get() == PresentationActor;
			});
			PresentationActor->Destroy();
		}
		else if (IsValid(MeshComponent))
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
		ActionEquipmentSlot = FTerEquipmentSlot();
	}
	SyncAttackTraceWeaponMesh();
	UpdateTransitionEffectTick();
}
