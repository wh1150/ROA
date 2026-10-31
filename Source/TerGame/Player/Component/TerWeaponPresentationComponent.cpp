// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerWeaponPresentationComponent.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifyQueue.h"
#include "Character/TerPresentationMesh.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "TransformMotion/TerFloatingMotionComponent.h"
#include "TransformMotion/TerTransformFollowComponent.h"
#include "TransformMotion/TerPresentationActor.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "TransformMotion/TerTransformTransitionComponent.h"
#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TransformMotion/TerWeaponScarComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWeaponPresentationComponent)

namespace TerWeaponPresentationComponentPrivate
{
	void GatherTargetMeshes(const AActor* PresentationActor, UMeshComponent* FallbackMesh, TArray<TObjectPtr<UMeshComponent>>& OutMeshes)
	{
		OutMeshes.Reset();
		if (PresentationActor)
		{
			const TInlineComponentArray<UMeshComponent*> Meshes(PresentationActor);
			for (UMeshComponent* Mesh : Meshes)
			{
				OutMeshes.Add(Mesh);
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
	if (!EquipmentSlot.IsValid() || !PresentationActorClass || !GetOwner() || !GetWorld())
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
	if (!EquipmentSlot.IsValid() || !PresentationMesh || !GetOwner())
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
	if (!Entry || !Entry->MeshComponent)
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

	const FName PreviousActionSocketName = Entry->ActionSocketName;
	const FTransform PreviousActionRelativeTransform = Entry->ActiveActionRelativeTransform;
	Entry->ActionSocketName = ActionSocketName;
	Entry->ActiveActionRelativeTransform = ActionRelativeTransform;
	if (!AttachPresentedMesh(*Entry, PresentationState, false, ActionTag))
	{
		Entry = PresentedMeshes.Find(EquipmentSlot);
		if (Entry)
		{
			Entry->ActionSocketName = PreviousActionSocketName;
			Entry->ActiveActionRelativeTransform = PreviousActionRelativeTransform;
		}
		return false;
	}
	// Effect units may run Blueprint code, so the entry is looked up again.
	Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry)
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

void UTerWeaponPresentationComponent::BeginPlay()
{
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
	TArray<FTerEquipmentSlot> EquipmentSlots;
	PresentedMeshes.GetKeys(EquipmentSlots);
	for (const FTerEquipmentSlot EquipmentSlot : EquipmentSlots)
	{
		RemovePresentedMesh(EquipmentSlot);
	}
	Super::EndPlay(EndPlayReason);
}

void UTerWeaponPresentationComponent::ReceiveWeaponPresentationStateChanged_Implementation(
	const FTerEquipmentSlot EquipmentSlot,
	const ETerWeaponPresentationState PresentationState)
{
	(void)PresentationState;
	if (UMeshComponent* MeshComponent = GetPresentedMesh(EquipmentSlot))
	{
		// The mesh only: children such as the avoidance shape keep their own visibility.
		MeshComponent->SetVisibility(true);
		MeshComponent->SetHiddenInGame(false);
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
	FTerPresentedMeshEntry& Entry,
	const ETerWeaponPresentationState PresentationState,
	const bool bSnapToTarget,
	const FGameplayTag& ActionTag)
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

	ETerWeaponPresentationState PreviousState = Entry.PresentationState;
	if (!bSnapToTarget && PreviousState == ETerWeaponPresentationState::Stowed &&
		PresentationState == ETerWeaponPresentationState::Action && TakeBackRecentStow(Entry))
	{
		PreviousState = ETerWeaponPresentationState::Action;
	}
	const bool bStowing = !bSnapToTarget && PreviousState == ETerWeaponPresentationState::Action &&
		PresentationState == ETerWeaponPresentationState::Stowed;
	Entry.StowedFromTime = -1.0;
	Entry.StowedFromGhost.Reset();
	if (const UWorld* World = GetWorld(); bStowing && World)
	{
		Entry.StowedFromTime = World->GetTimeSeconds();
		Entry.StowedFromTransform = TransitionComponent->GetComponentTransform();
	}

	// Drawing keeps the ghost on its previous anchor; stowing leaves it in world space.
	USceneComponent* PreviousParent = TransitionComponent->GetAttachParent();
	const FName PreviousSocketName = TransitionComponent->GetAttachSocketName();
	const FTransform PreviousTransform = Entry.PresentationActor
		? Entry.PresentationActor->GetActorTransform()
		: TransitionComponent->GetComponentTransform();
	const float RealVisibility = GetRealVisibility(Entry);
	// A new hand socket in Action only moves the weapon; units that change its look keep running.
	const bool bHandSocketChange = !bSnapToTarget && PreviousState == ETerWeaponPresentationState::Action &&
		PresentationState == ETerWeaponPresentationState::Action;
	StopRealEffects(Entry, ETerPresentationEffectStopReason::Superseded, bHandSocketChange);

	TransitionComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	USceneComponent* TransitionTargetComponent = nullptr;
	FName TransitionTargetSocketName = NAME_None;
	FTransform TransitionTargetRelativeTransform = FTransform::Identity;

	if (PresentationState == ETerWeaponPresentationState::Stowed)
	{
		USkeletalMeshComponent* AttachMesh = TerPresentationMesh::FindWithSocket(Owner, Entry.StowedTargetSocketName);
		USceneComponent* StowedTargetComponent = AttachMesh ? AttachMesh : Owner->GetRootComponent();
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
		USceneComponent* AttachParent = Owner->GetRootComponent();
		FName AttachSocketName = NAME_None;
		if (!Entry.ActionSocketName.IsNone())
		{
			if (USkeletalMeshComponent* CharacterMesh = TerPresentationMesh::FindWithSocket(Owner, Entry.ActionSocketName);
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
		TransitionTargetRelativeTransform = Entry.ActiveActionRelativeTransform;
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
			Context.ActionSocketName = Entry.ActionSocketName;
		}
		const int32 GhostRunsBefore = Entry.GhostRuns.Num();
		bTransformDriven = StartTransitionEffects(Entry, Context, PreviousTransform,
			bStowing ? nullptr : PreviousParent,
			bStowing ? NAME_None : PreviousSocketName, RealVisibility);
		if (bStowing && Entry.GhostRuns.Num() > GhostRunsBefore)
		{
			Entry.StowedFromGhost = Entry.GhostRuns.Last().Ghost;
		}
	}
	if (!bTransformDriven)
	{
		TransitionComponent->SetRelativeTransform(TransitionTargetRelativeTransform);
	}

	Entry.PresentationState = PresentationState;
	RefreshStowedAnchorMotion(Entry);
	return true;
}

bool UTerWeaponPresentationComponent::StartTransitionEffects(
	FTerPresentedMeshEntry& Entry,
	const FTerPresentationTransitionContext& BaseContext,
	const FTransform& GhostTransform,
	USceneComponent* GhostAnchor,
	const FName GhostAnchorSocketName,
	const float RealVisibility)
{
	using namespace TerWeaponPresentationComponentPrivate;

	const TArray<TObjectPtr<UTerPresentationTransitionEffect>> Templates = Entry.TransitionEffects;
	const bool bHasGhostUnit = Templates.ContainsByPredicate([](const UTerPresentationTransitionEffect* Template)
	{
		return Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Ghost;
	});

	// A ghost of a weapon that is not visible would show nothing.
	if (bHasGhostUnit && RealVisibility > UE_KINDA_SMALL_NUMBER)
	{
		if (ATerPresentationActor* Ghost = SpawnGhost(Entry, GhostTransform, GhostAnchor, GhostAnchorSocketName))
		{
			FTerPresentationGhostRun Run;
			Run.Ghost = Ghost;
			Run.bOnStowedAnchor = GhostAnchor && GhostAnchor == Entry.FloatingMotionComponent;
			for (const UTerPresentationTransitionEffect* Template : Templates)
			{
				if (Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Ghost)
				{
					if (UTerPresentationTransitionEffect* Effect = DuplicateObject<UTerPresentationTransitionEffect>(Template, this))
					{
						Run.Effects.Add(Effect);
					}
				}
			}
			Entry.GhostRuns.Add(Run);

			FTerPresentationTransitionContext GhostContext = BaseContext;
			GhostContext.PresentationActor = Ghost;
			GatherTargetMeshes(Ghost, nullptr, GhostContext.Meshes);
			GhostContext.InitialVisibility = RealVisibility;
			for (UTerPresentationTransitionEffect* Effect : Run.Effects)
			{
				Effect->StartEffect(GhostContext);
			}
		}
	}

	TArray<UTerPresentationTransitionEffect*> RealEffects;
	for (const UTerPresentationTransitionEffect* Template : Templates)
	{
		if (Template && Template->GetEffectTarget() == ETerPresentationEffectTarget::Real)
		{
			if (UTerPresentationTransitionEffect* Effect = DuplicateObject<UTerPresentationTransitionEffect>(Template, this))
			{
				RealEffects.Add(Effect);
				Entry.ActiveRealEffects.Add(Effect);
			}
		}
	}

	FTerPresentationTransitionContext RealContext = BaseContext;
	RealContext.PresentationActor = Entry.PresentationActor;
	GatherTargetMeshes(Entry.PresentationActor, Entry.MeshComponent, RealContext.Meshes);
	RealContext.InitialVisibility = 0.0f;
	bool bTransformDriven = false;
	for (UTerPresentationTransitionEffect* Effect : RealEffects)
	{
		Effect->StartEffect(RealContext);
		bTransformDriven |= Effect->DrivesRealTransform();
	}

	UpdateTransitionEffectTick();
	return bTransformDriven;
}

ATerPresentationActor* UTerWeaponPresentationComponent::SpawnGhost(
	const FTerPresentedMeshEntry& Entry,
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
	ATerPresentationActor* Ghost = World->SpawnActor<ATerPresentationActor>(Source->GetClass(), GhostTransform, SpawnParameters);
	if (!IsValid(Ghost))
	{
		return nullptr;
	}

	// The ghost is only a picture of the weapon: no collision, smear, or attack trace ever uses it.
	Ghost->SetActorEnableCollision(false);
	UStaticMeshComponent* SourceMesh = Source->GetMeshComponent();
	UStaticMeshComponent* GhostMesh = Ghost->GetMeshComponent();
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
	if (!Entry || !TransitionComponent || Entry->PresentationState != ETerWeaponPresentationState::Stowed ||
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
	StopRealEffects(*Entry, ETerPresentationEffectStopReason::Superseded);
	TransitionComponent->CancelTransition();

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
	Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry)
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
		auto KeepsRunning = [](const UTerPresentationTransitionEffect* Effect) { return IsValid(Effect) && !Effect->DrivesRealTransform(); };
		Entry.ActiveRealEffects = Effects.FilterByPredicate(KeepsRunning);
		Effects.RemoveAll(KeepsRunning);
	}
	for (UTerPresentationTransitionEffect* Effect : Effects)
	{
		if (IsValid(Effect))
		{
			Effect->StopEffect(Reason);
		}
	}
}

void UTerWeaponPresentationComponent::StopGhostRuns(
	FTerPresentedMeshEntry& Entry,
	const ETerPresentationEffectStopReason Reason)
{
	TArray<FTerPresentationGhostRun> Runs = MoveTemp(Entry.GhostRuns);
	Entry.GhostRuns.Reset();
	for (FTerPresentationGhostRun& Run : Runs)
	{
		for (UTerPresentationTransitionEffect* Effect : Run.Effects)
		{
			if (IsValid(Effect))
			{
				Effect->StopEffect(Reason);
			}
		}
		if (IsValid(Run.Ghost))
		{
			Run.Ghost->Destroy();
		}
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
	const FTransform HandTransform = Entry.StowedFromTransform;
	ATerPresentationActor* Ghost = Entry.StowedFromGhost.Get();
	Entry.StowedFromTime = -1.0;
	Entry.StowedFromGhost.Reset();
	FTerPresentationGhostRun GhostRun;
	const int32 RunIndex = Ghost
		? Entry.GhostRuns.IndexOfByPredicate([Ghost](const FTerPresentationGhostRun& Run) { return Run.Ghost == Ghost; })
		: INDEX_NONE;
	if (RunIndex != INDEX_NONE)
	{
		GhostRun = Entry.GhostRuns[RunIndex];
		Entry.GhostRuns.RemoveAt(RunIndex);
	}

	StopRealEffects(Entry, ETerPresentationEffectStopReason::Superseded);
	for (UTerPresentationTransitionEffect* Effect : GhostRun.Effects)
	{
		if (IsValid(Effect))
		{
			Effect->StopEffect(ETerPresentationEffectStopReason::Removed);
		}
	}
	if (IsValid(GhostRun.Ghost))
	{
		GhostRun.Ghost->Destroy();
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
	// Effect units may run Blueprint code, so every step looks the entry up again instead of holding references.
	FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry)
	{
		return;
	}

	bool bAnchorUseChanged = false;
	const TArray<TObjectPtr<UTerPresentationTransitionEffect>, TInlineAllocator<4>> RealEffects(Entry->ActiveRealEffects);
	for (UTerPresentationTransitionEffect* Effect : RealEffects)
	{
		Entry = PresentedMeshes.Find(EquipmentSlot);
		if (!Entry || !IsValid(Effect) || !Entry->ActiveRealEffects.Contains(Effect))
		{
			continue;
		}
		if (Effect->TickEffect(DeltaTime))
		{
			Entry = PresentedMeshes.Find(EquipmentSlot);
			if (Entry && Entry->ActiveRealEffects.RemoveSingle(Effect) > 0)
			{
				Effect->StopEffect(ETerPresentationEffectStopReason::Completed);
				// A finished carrying unit hands the Stowed weapon back to avoidance.
				bAnchorUseChanged |= Effect->DrivesRealTransform();
			}
		}
	}

	Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry)
	{
		return;
	}
	TArray<ATerPresentationActor*, TInlineAllocator<4>> Ghosts;
	for (const FTerPresentationGhostRun& Run : Entry->GhostRuns)
	{
		Ghosts.Add(Run.Ghost);
	}

	for (ATerPresentationActor* Ghost : Ghosts)
	{
		auto FindRun = [this, EquipmentSlot, Ghost]() -> FTerPresentationGhostRun*
		{
			FTerPresentedMeshEntry* CurrentEntry = PresentedMeshes.Find(EquipmentSlot);
			return CurrentEntry
				? CurrentEntry->GhostRuns.FindByPredicate([Ghost](const FTerPresentationGhostRun& Run) { return Run.Ghost == Ghost; })
				: nullptr;
		};

		FTerPresentationGhostRun* Run = FindRun();
		if (!Run)
		{
			continue;
		}
		const bool bGhostAlive = IsValid(Ghost);
		const TArray<TObjectPtr<UTerPresentationTransitionEffect>, TInlineAllocator<4>> GhostEffects(Run->Effects);
		for (UTerPresentationTransitionEffect* Effect : GhostEffects)
		{
			Run = FindRun();
			if (!Run || !IsValid(Effect) || !Run->Effects.Contains(Effect))
			{
				continue;
			}
			// A ghost destroyed from outside ends its units at once.
			if (!bGhostAlive || Effect->TickEffect(DeltaTime))
			{
				Run = FindRun();
				if (Run && Run->Effects.RemoveSingle(Effect) > 0)
				{
					Effect->StopEffect(bGhostAlive ? ETerPresentationEffectStopReason::Completed : ETerPresentationEffectStopReason::Removed);
				}
			}
		}

		Run = FindRun();
		if (Run && Run->Effects.IsEmpty())
		{
			if (FTerPresentedMeshEntry* CurrentEntry = PresentedMeshes.Find(EquipmentSlot))
			{
				CurrentEntry->GhostRuns.RemoveAll([Ghost](const FTerPresentationGhostRun& GhostRun) { return GhostRun.Ghost == Ghost; });
			}
			if (IsValid(Ghost))
			{
				Ghost->Destroy();
			}
			bAnchorUseChanged = true;
		}
	}

	if (bAnchorUseChanged)
	{
		if (FTerPresentedMeshEntry* CurrentEntry = PresentedMeshes.Find(EquipmentSlot))
		{
			RefreshStowedAnchorMotion(*CurrentEntry);
		}
	}
}

void UTerWeaponPresentationComponent::RefreshStowedAnchorMotion(FTerPresentedMeshEntry& Entry) const
{
	const bool bStowed = Entry.PresentationState == ETerWeaponPresentationState::Stowed;
	const bool bAnchorInUse = bStowed ||
		Entry.GhostRuns.ContainsByPredicate([](const FTerPresentationGhostRun& Run) { return Run.bOnStowedAnchor; });
	const bool bCarried = Entry.ActiveRealEffects.ContainsByPredicate([](const UTerPresentationTransitionEffect* Effect)
	{
		return Effect && Effect->DrivesRealTransform();
	});
	if (Entry.FollowComponent)
	{
		Entry.FollowComponent->SetFollowEnabled(bAnchorInUse);
		Entry.FollowComponent->SetAvoidanceActive(bStowed && !bCarried);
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

	if (UTerAttackTraceComponent* AttackTraceComponent = Owner->FindComponentByClass<UTerAttackTraceComponent>())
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
		if (Entry->PresentationState == ETerWeaponPresentationState::Action)
		{
			Entry->PresentationState = ETerWeaponPresentationState::Stowed;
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
