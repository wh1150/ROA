#include "Player/Abilities/TerGameplayAbility_Rest.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Interaction/TerInteractable.h"
#include "Interaction/TerInteractableActor.h"
#include "Interaction/TerInteractionPlacement.h"
#include "MotionWarpingComponent.h"
#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Streaming/TerWorldStreamingSubsystem.h"
#include "LoadingScreenManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_Rest)

namespace TerGameplayAbility_RestPrivate
{
	const FName SeatWarpTarget(TEXT("Ter.Rest.Seat"));
	const FName ExitWarpTarget(TEXT("Ter.Rest.Exit"));
}

UTerGameplayAbility_Rest::UTerGameplayAbility_Rest()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Rest));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Attack);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_ChargeInput);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Charge);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_UseItem);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Attack);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_ChargeInput);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Charge);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Dash);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Guard);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_UseItem);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
}

bool UTerGameplayAbility_Rest::Start(ATerCharacter* Character, AActor* Target, UTerInteractionAction_Rest* Action,
	ETerRestStartMode Mode, const FTerRestPlacement* Placement)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	const ATerPlayerController* Controller = IsValid(Character) ? Cast<ATerPlayerController>(Character->GetController()) : nullptr;
	if (!ASC || !Character->HasAuthority() || ASC->GetAvatarActor() != Character || !Controller || Controller->IsPauseMenuOpen()
		|| !IsValid(Target) || Target->GetWorld() != Character->GetWorld() || !IsValid(Action) || !Action->CanExecute(Character, Target))
	{
		return false;
	}
	if (Mode == ETerRestStartMode::Interaction
		&& !Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}

	FGameplayEventData Request;
	Request.Instigator = Character;
	Request.Target = Target;
	Request.OptionalObject = Action;
	Request.EventMagnitude = static_cast<uint8>(Mode);
	if (Placement)
	{
		FGameplayAbilityTargetData_LocationInfo* Locations = new FGameplayAbilityTargetData_LocationInfo();
		Locations->SourceLocation.LiteralTransform = Placement->Approach;
		Locations->TargetLocation.LiteralTransform = Placement->Seat;
		Request.TargetData.Add(Locations);
	}
	FGameplayAbilitySpec Spec(StaticClass(), 1, INDEX_NONE, Action);
	return ASC->GiveAbilityAndActivateOnce(Spec, &Request).IsValid();
}

void UTerGameplayAbility_Rest::BeginSeatCollision()
{
	ATerCharacter* Character = RestCharacter.Get();
	UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	TArray<AActor*> Furniture;
	UTerInteractionAction_Rest::GetRestCollisionActors(RestPoint.Get(), Furniture);
	UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	for (AActor* Actor : Furniture)
	{
		const bool bReclaimed = Movement && Movement->ClaimDeferredActorCollisionRestore(Actor);
		if (bReclaimed || !Capsule->GetMoveIgnoreActors().Contains(Actor))
		{
			Capsule->IgnoreActorWhenMoving(Actor, true);
			AddedCollisionIgnores.Add(Actor);
		}
	}
	bSeatCollisionActive = true;
}

void UTerGameplayAbility_Rest::ReleaseSeatCollision()
{
	if (ATerCharacter* Character = RestCharacter.Get())
	{
		for (const TWeakObjectPtr<AActor>& Actor : AddedCollisionIgnores)
		{
			if (Actor.IsValid())
			{
				Character->GetCapsuleComponent()->IgnoreActorWhenMoving(Actor.Get(), false);
			}
		}
	}
	AddedCollisionIgnores.Reset();
	bSeatCollisionActive = false;
}

void UTerGameplayAbility_Rest::ConfigureMotionWarping()
{
	ATerCharacter* Character = RestCharacter.Get();
	UMotionWarpingComponent* Warping = Character->FindComponentByClass<UMotionWarpingComponent>();
	if (!Warping)
	{
		Warping = NewObject<UMotionWarpingComponent>(Character);
		Warping->RegisterComponent();
		bCreatedMotionWarping = true;
	}
	RestMotionWarping = Warping;
	// Rest modifiers use the standard WarpToFeetLocation setting, rather than capsule-center targets.
	const FVector FeetOffset(0.0f, 0.0f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FTransform SeatTarget = RestPlacement.Seat;
	FTransform ExitTarget = RestPlacement.Approach;
	SeatTarget.AddToTranslation(FeetOffset);
	ExitTarget.AddToTranslation(FeetOffset);
	Warping->AddOrUpdateWarpTargetFromTransform(TerGameplayAbility_RestPrivate::SeatWarpTarget, SeatTarget);
	Warping->AddOrUpdateWarpTargetFromTransform(TerGameplayAbility_RestPrivate::ExitWarpTarget, ExitTarget);
}

void UTerGameplayAbility_Rest::ReleaseMotionWarping()
{
	if (UMotionWarpingComponent* Warping = RestMotionWarping.Get())
	{
		Warping->RemoveWarpTarget(TerGameplayAbility_RestPrivate::SeatWarpTarget);
		Warping->RemoveWarpTarget(TerGameplayAbility_RestPrivate::ExitWarpTarget);
		if (bCreatedMotionWarping)
		{
			Warping->DestroyComponent();
		}
	}
	RestMotionWarping.Reset();
	bCreatedMotionWarping = false;
}

bool UTerGameplayAbility_Rest::TryExitSeat(bool bForcedCancellation)
{
	ATerCharacter* Character = RestCharacter.Get();
	if (!IsValid(Character) || !bSeatCollisionActive)
	{
		return true;
	}
	if (bForcedCancellation && TerInteractionPlacement::IsStandingPlacementClear(Character, Character->GetActorTransform()))
	{
		return true;
	}

	const FTransform Candidates[] =
	{
		ExitTransform,
		LastSafeTransform
	};
	// Normal stand follows the authored exit; cancellation needs a position that permits immediate collision restoration.
	const int32 CandidateCount = bForcedCancellation ? UE_ARRAY_COUNT(Candidates) : 1;
	AActor* IgnoredFurniture = bForcedCancellation ? nullptr : RestPoint.Get();
	TArray<AActor*> IgnoredActors;
	UTerInteractionAction_Rest::GetRestCollisionActors(IgnoredFurniture, IgnoredActors);
	for (int32 Index = 0; Index < CandidateCount; ++Index)
	{
		if (TerInteractionPlacement::IsStandingPlacementClear(Character, Candidates[Index], nullptr, IgnoredActors)
			&& UTerInteractionAction_Rest::IsTransitionPathClear(Character, RestPoint.Get(),
				Character->GetActorTransform(), Candidates[Index]))
		{
			Character->SetActorTransform(Candidates[Index], false, nullptr, ETeleportType::TeleportPhysics);
			return true;
		}
	}
	return false;
}

UTerGameplayAbility_Rest* UTerGameplayAbility_Rest::FindActive(ATerCharacter* Character)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (!ASC || !ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest))
	{
		return nullptr;
	}
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.IsActive())
		{
			UTerGameplayAbility_Rest* Rest = Cast<UTerGameplayAbility_Rest>(Spec.GetPrimaryInstance());
			if (Rest && !Rest->bEnding && Rest->RestCharacter.Get() == Character)
			{
				return Rest;
			}
		}
	}
	return nullptr;
}

bool UTerGameplayAbility_Rest::ConsumeExitInput(ATerCharacter* Character, bool bFromRestMenuBack)
{
	if (UTerGameplayAbility_Rest* Rest = FindActive(Character))
	{
		ATerPlayerController* Controller = Cast<ATerPlayerController>(Character->GetController());
		if (Rest->Phase == EPhase::Waiting && Rest->bExitInputEnabled
			&& (!Controller || !Controller->IsTransitionInputBlocked())
			&& (bFromRestMenuBack || !Controller || !Controller->IsRestMenuOpen()))
		{
			if (Controller && !bFromRestMenuBack && Controller->RestMenuSession.Get() == Rest)
			{
				Controller->ResetRestMenuTracking();
			}
			Rest->BeginRise();
		}
		return true;
	}
	return false;
}

bool UTerGameplayAbility_Rest::IsSeatedReady(ATerCharacter* Character)
{
	const UTerGameplayAbility_Rest* Rest = FindActive(Character);
	return Rest && Rest->IsSessionCurrent() && Rest->bSeatedStart && Rest->Phase == EPhase::Waiting;
}

bool UTerGameplayAbility_Rest::EnableExitInput(ATerCharacter* Character)
{
	if (UTerGameplayAbility_Rest* Rest = FindActive(Character); Rest && IsSeatedReady(Character))
	{
		if (!Rest->bExitInputEnabled)
		{
			Rest->bExitInputEnabled = true;
			Rest->NotifyRestMenuReady();
		}
		return true;
	}
	return false;
}

void UTerGameplayAbility_Rest::AbortForCharacter(ATerCharacter* Character)
{
	if (UTerGameplayAbility_Rest* Rest = FindActive(Character))
	{
		Rest->Abort();
	}
}

bool UTerGameplayAbility_Rest::PrepareForLoad(ATerCharacter* Character)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (!ASC || !Character->HasAuthority() || ASC->GetAvatarActor() != Character
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return false;
	}
	ASC->ResetActionInput();
	// Some actions (e.g. Dash) own a blocker tag without an asset tag. Preserve only equipment passives.
	const FGameplayTagContainer PreservedAbilities(TerCombatGameplayTags::Ability_EquipmentPassive);
	ASC->CancelAbilities(nullptr, &PreservedAbilities);
	if (!IsValid(Character) || ASC->GetAvatarActor() != Character)
	{
		return false;
	}
	if (UTerPlayerCombatComponent* Combat = Character->FindComponentByClass<UTerPlayerCombatComponent>())
	{
		Combat->StopGuardReaction();
		if (!IsValid(Character) || ASC->GetAvatarActor() != Character)
		{
			return false;
		}
		Combat->FinishReaction();
	}
	if (!IsValid(Character) || ASC->GetAvatarActor() != Character
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return false;
	}
	// Keep this aligned with Rest admission, excluding death and the separately aborted Rest session.
	FGameplayTagContainer CleanupTags = GetDefault<UTerGameplayAbility_Rest>()->ActivationBlockedTags;
	CleanupTags.RemoveTag(TerCombatGameplayTags::State_Dead);
	CleanupTags.RemoveTag(TerPlayerTags::State_Action_Rest);
	FGameplayTagContainer OwnedTags;
	ASC->GetOwnedGameplayTags(OwnedTags);
	CleanupTags.AppendTags(OwnedTags.Filter(CleanupTags));
	for (const FGameplayTag Tag : CleanupTags)
	{
		ASC->SetLooseGameplayTagCount(Tag, 0);
	}
	ASC->ResetActionInput();
	return IsValid(Character) && ASC->GetAvatarActor() == Character
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

bool UTerGameplayAbility_Rest::IsSessionCurrent() const
{
	const ATerCharacter* Character = RestCharacter.Get();
	const UAbilitySystemComponent* ASC = RestASC.Get();
	const UWorld* World = Character ? Character->GetWorld() : nullptr;
	return IsActive() && !bEnding && IsValid(Character) && IsValid(RestPoint.Get()) && IsValid(RestAction)
		&& World && !World->bIsTearingDown && ASC && ASC->GetAvatarActor() == Character
		&& Character->GetController() && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

void UTerGameplayAbility_Rest::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	RestCharacter = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	RestWorld = RestCharacter.IsValid() ? RestCharacter->GetWorld() : nullptr;
	RestASC = GetAbilitySystemComponentFromActorInfo();
	RestPoint = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
	RestAction = TriggerEventData ? const_cast<UTerInteractionAction_Rest*>(Cast<UTerInteractionAction_Rest>(TriggerEventData->OptionalObject.Get())) : nullptr;
	const ETerRestStartMode Mode = TriggerEventData ? static_cast<ETerRestStartMode>(static_cast<uint8>(TriggerEventData->EventMagnitude)) : ETerRestStartMode::Interaction;
	bSeatedStart = Mode != ETerRestStartMode::Interaction;
	bExitInputEnabled = Mode != ETerRestStartMode::SeatedPresentationHeld && Mode != ETerRestStartMode::SeatedWithRestProcessingHeld;
	bProcessRest = Mode == ETerRestStartMode::Interaction || Mode == ETerRestStartMode::SeatedWithRestProcessing
		|| Mode == ETerRestStartMode::SeatedWithRestProcessingHeld;
	ATerCharacter* Character = RestCharacter.Get();
	const UTerWorldProgressComponent* Progress = RestPoint.IsValid() ? RestPoint->FindComponentByClass<UTerWorldProgressComponent>() : nullptr;
	if (!IsSessionCurrent() || !Character->HasAuthority() || !Progress || !Progress->IsProgressReady()
		|| (!bSeatedStart && !Character->GetCharacterMovement()->IsMovingOnGround())
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		Abort();
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}

	FTerInteractionApproachPlan Plan;
	if (!bSeatedStart)
	{
		if (!RestPoint->IsA<ATerInteractableActor>())
		{
			Abort();
			return;
		}

		const FTerInteractionApproachSettings& Approach = RestAction->GetApproach();
		Plan.AcceptanceRadius = Approach.PointAcceptanceRadius;
		Plan.Speeds = Approach.Speeds;
	}

	// Capture the actual pre-rest position before ignoring furniture or beginning approach movement.
	LastSafeTransform = Character->GetActorTransform();
	ExitTransform = LastSafeTransform;
	BeginSeatCollision();

	const FGameplayAbilityTargetData* PlacementData = TriggerEventData ? TriggerEventData->TargetData.Get(0) : nullptr;
	if (PlacementData && PlacementData->GetScriptStruct() == FGameplayAbilityTargetData_LocationInfo::StaticStruct())
	{
		const FGameplayAbilityTargetData_LocationInfo* Locations = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(PlacementData);
		RestPlacement.Approach = Locations->SourceLocation.GetTargetingTransform();
		RestPlacement.Seat = Locations->TargetLocation.GetTargetingTransform();
		RestPlacement.SitDownMontage = nullptr;
		if (RestPlacement.Approach.ContainsNaN() || RestPlacement.Seat.ContainsNaN())
		{
			Abort();
			return;
		}
	}
	else if (!RestAction->ResolvePlacement(Character, RestPoint.Get(), bSeatedStart, RestPlacement))
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': no clear standing approach and seat pair."), *GetNameSafe(RestPoint.Get()));
		Abort();
		return;
	}
	ExitTransform = RestPlacement.Approach;

	Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	RestPoint->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UAbilitySystemComponent* ASC = RestASC.Get();
	DeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	ReactingHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).AddUObject(this, &ThisClass::HandleInvalidState);
	UAbilityTask_WaitGameplayEvent* DamageTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerEventTags::Damaged);
	DamageTask->EventReceived.AddDynamic(this, &ThisClass::HandleDamaged);
	DamageTask->ReadyForActivation();
	CastChecked<UTerPlayerAbilitySystemComponent>(ASC)->ResetActionInput();
	if (UTerLockOnComponent* LockOn = Character->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}

	if (bSeatedStart)
	{
		HandleApproachFinished(true);
		return;
	}
	Phase = EPhase::Approaching;
	FTerInteractionOption Option;
	Option.Target = RestPoint.Get();
	Option.Action = RestAction;
	FTransform FloorGoal = RestPlacement.Approach;
	FloorGoal.AddToTranslation(FVector(0.0f, 0.0f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	Plan.Mode = ETerInteractionApproachMode::Points;
	Plan.ApproachFloor = FloorGoal;
	// Keep the complete resolved pair in the shared plan; Rest still owns its arrival warp targets.
	Plan.bHasArrival = true;
	Plan.ArrivalFloor = RestPlacement.Seat;
	Plan.ArrivalFloor.AddToTranslation(FVector(0.0f, 0.0f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	UTerAbilityTask_InteractionApproach* Task = UTerAbilityTask_InteractionApproach::CreateWithPlan(this, Option, Plan);
	Task->Finished.AddDynamic(this, &ThisClass::HandleApproachFinished);
	Task->ReadyForActivation();
}

void UTerGameplayAbility_Rest::HandleApproachFinished(bool bSucceeded)
{
	if (!IsActive() || bEnding) return;
	ATerCharacter* Character = RestCharacter.Get();
	if (!bSucceeded || !IsSessionCurrent()
		|| (!bSeatedStart && !ITerInteractable::Execute_CanInteract(RestPoint.Get(), Character)))
	{
		Abort();
		return;
	}
	if (!bSeatedStart && !RestAction->CanStartSeatTransition(Character, RestPoint.Get(), RestPlacement))
	{
		Abort();
		return;
	}
	TArray<AActor*> IgnoredFurniture;
	UTerInteractionAction_Rest::GetRestCollisionActors(RestPoint.Get(), IgnoredFurniture);
	if (bSeatedStart && (!TerInteractionPlacement::IsStandingPlacementClear(Character, RestPlacement.Approach,
		nullptr, IgnoredFurniture)
		|| !UTerInteractionAction_Rest::IsTransitionPathClear(Character, RestPoint.Get(),
			RestPlacement.Approach, RestPlacement.Seat)))
	{
		Abort();
		return;
	}
	if (TerInteractionPlacement::IsStandingPlacementClear(Character, Character->GetActorTransform()))
	{
		LastSafeTransform = Character->GetActorTransform();
	}
	ConfigureMotionWarping();
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	PreviousMovementMode = Movement->MovementMode;
	PreviousCustomMode = Movement->CustomMovementMode;
	bPreviousControllerYaw = Character->bUseControllerRotationYaw;
	bMovementLocked = true;
	Character->bUseControllerRotationYaw = false;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	bRestStartedSent = true;
	// A listener may cancel synchronously. Deliver Started to all listeners before its matching Ended.
	IncrementListLock();
	BroadcastPresentation(ETerRestPresentationEvent::RestStarted);
	DecrementListLock();
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (bSeatedStart)
	{
		Character->SetActorTransform(RestPlacement.Seat, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (bSeatedStart)
	{
		Phase = EPhase::Covering;
		bFogActive = true;
		PlayMontage(RestAction->GetSeatedLoopMontage());
		NotifyFogCovered();
	}
	else
	{
		Phase = EPhase::Sitting;
		Movement->SetMovementMode(MOVE_Flying);
		BeginCover();
		if (IsSessionCurrent())
		{
			PlayMontage(RestPlacement.SitDownMontage);
		}
	}
}

void UTerGameplayAbility_Rest::PlayMontage(UAnimMontage* Montage)
{
	// Keep the outgoing pose until Montage_Play crossfades using the incoming montage's blend-in.
	StopRestMontage(Montage == nullptr);
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (!Montage)
	{
		HandleMontageCompleted();
		return;
	}
	PlayingMontage = Montage;
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, Montage, 1.0f, NAME_None, true);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	if (Phase == EPhase::Sitting)
	{
		// Start the seated loop before the sit montage blends back to the base pose.
		MontageTask->OnBlendOut.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	}
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	if (Phase == EPhase::Sitting || Phase == EPhase::Rising)
	{
		// Also handles an accidentally looping sit/stand montage or a missing end callback.
		GetWorld()->GetTimerManager().SetTimer(MontageTimer, this, &ThisClass::HandleMontageCompleted, FMath::Max(0.1f, Montage->GetPlayLength() + 0.5f));
	}
	MontageTask->ReadyForActivation();
}

void UTerGameplayAbility_Rest::StopRestMontage(bool bStopAnimation)
{
	if (UWorld* World = RestWorld.Get())
	{
		World->GetTimerManager().ClearTimer(MontageTimer);
	}
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveAll(this);
		MontageTask->OnBlendOut.RemoveAll(this);
		MontageTask->OnInterrupted.RemoveAll(this);
		MontageTask->OnCancelled.RemoveAll(this);
		MontageTask->EndTask();
		MontageTask = nullptr;
	}
	if (bStopAnimation && PlayingMontage)
	{
		UAbilitySystemComponent* ASC = RestASC.Get();
		if (ASC && ASC->GetAvatarActor() == RestCharacter.Get() && ASC->GetAnimatingAbility() == this)
		{
			ASC->CurrentMontageStop(0.1f);
		}
		else if (ATerCharacter* Character = RestCharacter.Get())
		{
			if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance())
			{
				Anim->Montage_Stop(0.1f, PlayingMontage);
			}
		}
		PlayingMontage = nullptr;
	}
}

void UTerGameplayAbility_Rest::HandleMontageCompleted()
{
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (Phase == EPhase::Sitting)
	{
		ATerCharacter* Character = RestCharacter.Get();
		if (!UTerInteractionAction_Rest::IsTransitionPathClear(Character, RestPoint.Get(),
			Character->GetActorTransform(), RestPlacement.Seat))
		{
			Abort();
			return;
		}
		Character->GetCharacterMovement()->StopMovementImmediately();
		Character->GetCharacterMovement()->DisableMovement();
		Character->SetActorTransform(RestPlacement.Seat, false, nullptr, ETeleportType::TeleportPhysics);
		if (!IsSessionCurrent())
		{
			return;
		}
		Phase = EPhase::Covering;
		PlayMontage(RestAction->GetSeatedLoopMontage());
		TryProcessCoveredRest();
	}
	else if (Phase == EPhase::Rising)
	{
		bStandFinished = true;
		TryFinishRise();
	}
}

void UTerGameplayAbility_Rest::BeginCover()
{
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	bFogActive = true;
	const float Timeout = FMath::Max(0.01f, RestAction->GetCoverTimeout());
	GetWorld()->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::HandleCoverTimeout, Timeout);
	BroadcastPresentation(ETerRestPresentationEvent::CoverStarted, Timeout);
}

void UTerGameplayAbility_Rest::NotifyFogCovered()
{
	if (!IsActive() || bEnding || bFogCovered || (Phase != EPhase::Covering && Phase != EPhase::Sitting))
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(FogTimer);
	bFogCovered = true;
	BroadcastPresentation(ETerRestPresentationEvent::Covered);
	TryProcessCoveredRest();
}

void UTerGameplayAbility_Rest::TryProcessCoveredRest()
{
	if (!IsActive() || bEnding || Phase != EPhase::Covering || !bFogCovered)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	Phase = EPhase::Processing;
	if (bProcessRest)
	{
		if (!ProcessRest())
		{
			Abort();
			return;
		}
	}
	if (bWaitingForWorldRestore)
	{
		return;
	}
	ContinueCoveredRest();
}

void UTerGameplayAbility_Rest::ContinueCoveredRest()
{
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (bSeatedStart && !bExitInputEnabled)
	{
		// GameMode owns the cover and releases exit input after its fade-in.
		Phase = EPhase::Waiting;
		bFogActive = false;
		return;
	}

	if (TickPlayerWorldStreaming(0.0f))
	{
		PlayerWorldStreamingTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ThisClass::TickPlayerWorldStreaming), 0.05f);
	}
}

bool UTerGameplayAbility_Rest::TickPlayerWorldStreaming(float DeltaTime)
{
	if (!IsSessionCurrent())
	{
		Abort();
		return false;
	}

	APlayerController* Controller = Cast<APlayerController>(RestCharacter->GetController());
	const bool bPlayerStreamingReady = !Controller || UTerWorldStreamingSubsystem::PollPlayerWorldStreaming(
		*Controller, PlayerWorldStreamingWaitStartedAt, TEXT("Rest interaction"));
	if (!IsSessionCurrent())
	{
		Abort();
		return false;
	}
	if (!bPlayerStreamingReady)
	{
		return true;
	}

	ClearPlayerWorldStreamingWait();
	Phase = EPhase::Holding;
	const float Hold = RestAction->GetCoveredHoldDuration();
	if (FMath::IsFinite(Hold) && Hold > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::BeginReveal, Hold);
	}
	else
	{
		BeginReveal();
	}
	return false;
}

void UTerGameplayAbility_Rest::ClearPlayerWorldStreamingWait()
{
	FTSTicker::GetCoreTicker().RemoveTicker(PlayerWorldStreamingTicker);
	PlayerWorldStreamingTicker.Reset();
	PlayerWorldStreamingWaitStartedAt = 0.0;
}

bool UTerGameplayAbility_Rest::ProcessRest()
{
	if (bProcessedRest)
	{
		return IsSessionCurrent();
	}
	bProcessedRest = true;
	ATerPlayerState* Player = Cast<ATerPlayerState>(RestASC->GetOwnerActor());
	if (!Player || !Player->RestoreForRestOrRespawn())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': incomplete player recovery; continuing reset/record/save."), *GetNameSafe(RestPoint.Get()));
	}
	if (!IsSessionCurrent())
	{
		return false;
	}
	UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	if (!Reset || !Streaming)
	{
		return false;
	}
	bWaitingForWorldRestore = true;
	WorldRestoreHandle = Streaming->OnRestorationFinished.AddUObject(this, &ThisClass::HandleWorldRestored);
	if (!Reset->RequestWorldReset(ETerWorldResetReason::Rest))
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': world reset request failed."), *GetNameSafe(RestPoint.Get()));
		Streaming->OnRestorationFinished.Remove(WorldRestoreHandle);
		bWaitingForWorldRestore = false;
		return false;
	}
	ExpectedWorldRestore = Streaming->GetRestorationId();
	return IsSessionCurrent();
}

void UTerGameplayAbility_Rest::HandleWorldRestored(FGuid RestorationId, bool bSuccess, FText Error)
{
	if (RestorationId != ExpectedWorldRestore || !IsActive() || bEnding
		|| !bWaitingForWorldRestore || Phase != EPhase::Processing)
	{
		return;
	}
	GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->OnRestorationFinished.Remove(WorldRestoreHandle);
	WorldRestoreHandle.Reset();
	bWaitingForWorldRestore = false;
	if (!bSuccess)
	{
		if (ULoadingScreenManager* Loading = GetWorld()->GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
		{
			Loading->SetLoadingFailure(Error.ToString());
		}
		if (RestCharacter.IsValid())
		{
			if (ATerPlayerController* Controller = Cast<ATerPlayerController>(RestCharacter->GetController()))
			{
				Controller->SetTransitionInputBlocked(true);
			}
		}
		Abort();
		return;
	}
	if (!RecordRestAndSave())
	{
		Abort();
		return;
	}
	ContinueCoveredRest();
}

bool UTerGameplayAbility_Rest::RecordRestAndSave()
{
	if (!IsSessionCurrent())
	{
		return false;
	}
	UTerWorldProgressComponent* Progress = RestPoint->FindComponentByClass<UTerWorldProgressComponent>();
	const bool bRestChanged = Progress && Progress->RecordAsLastRest();
	if (!bRestChanged)
	{
		const UTerWorldProgressSubsystem* WorldProgress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
		const bool bAlreadyRecorded = Progress && Progress->IsPersistentParticipant() && Progress->IsProgressReady()
			&& WorldProgress && WorldProgress->IsProgressReady() && GetWorld()->GetNetMode() != NM_Client
			&& Progress->GetPersistentId().IsValid()
			&& WorldProgress->GetLastRestPoint().MapPackage == WorldProgress->GetCurrentMapPackage()
			&& WorldProgress->GetLastRestId() == Progress->GetPersistentId();
		if (!bAlreadyRecorded)
		{
			UE_LOG(LogTer, Warning, TEXT("Rest '%s': last-rest recording failed."), *GetNameSafe(RestPoint.Get()));
		}
	}
	if (!IsSessionCurrent())
	{
		return false;
	}
	UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	UTerSaveGameSubsystem* Save = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const UTerExperienceManagerComponent* Experience = GameState
		? GameState->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
	if (!Experience || !Experience->IsExperienceLoaded() || !Experience->GetCurrentExperienceChecked()->bSupportsSaveRuntime)
	{
		UE_LOG(LogTer, Verbose, TEXT("Rest '%s': skipping AutoSave; Experience does not support save runtime."), *GetNameSafe(RestPoint.Get()));
	}
	else if (!Save || !Save->RequestAutoSave())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': AutoSave request failed."), *GetNameSafe(RestPoint.Get()));
	}
	return IsSessionCurrent();
}

void UTerGameplayAbility_Rest::BeginReveal()
{
	if (!IsActive() || bEnding || Phase != EPhase::Holding)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	Phase = EPhase::Revealing;
	const float Timeout = FMath::Max(0.01f, RestAction->GetRevealTimeout());
	GetWorld()->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::HandleRevealTimeout, Timeout);
	BroadcastPresentation(ETerRestPresentationEvent::RevealStarted, Timeout);
}

void UTerGameplayAbility_Rest::BeginRise()
{
	if (!IsActive() || bEnding || Phase != EPhase::Waiting)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	ATerCharacter* Character = RestCharacter.Get();
	TArray<AActor*> IgnoredFurniture;
	UTerInteractionAction_Rest::GetRestCollisionActors(RestPoint.Get(), IgnoredFurniture);
	if (!TerInteractionPlacement::IsStandingPlacementClear(Character, RestPlacement.Approach, nullptr, IgnoredFurniture)
		|| !UTerInteractionAction_Rest::IsTransitionPathClear(Character, RestPoint.Get(),
			Character->GetActorTransform(), RestPlacement.Approach))
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': exit blocked; remaining seated until the next exit request."),
			*GetNameSafe(RestPoint.Get()));
		return;
	}
	ExitTransform = RestPlacement.Approach;
	if (UMotionWarpingComponent* Warping = RestMotionWarping.Get())
	{
		FTransform ExitTarget = ExitTransform;
		ExitTarget.AddToTranslation(FVector(0.0f, 0.0f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		Warping->AddOrUpdateWarpTargetFromTransform(TerGameplayAbility_RestPrivate::ExitWarpTarget, ExitTarget);
	}
	Phase = EPhase::Rising;
	bStandFinished = false;
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	BroadcastPresentation(ETerRestPresentationEvent::RiseStarted);
	if (!IsSessionCurrent())
	{
		return;
	}
	PlayMontage(RestAction->GetStandMontage());
}

void UTerGameplayAbility_Rest::NotifyFogRevealed()
{
	if (!IsActive() || bEnding || Phase != EPhase::Revealing || bFogRevealed)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(FogTimer);
	bFogRevealed = true;
	bFogActive = false;
	Phase = EPhase::Waiting;
	BroadcastPresentation(ETerRestPresentationEvent::Revealed);
	NotifyRestMenuReady();
}

void UTerGameplayAbility_Rest::TryFinishRise()
{
	if (IsActive() && !bEnding && Phase == EPhase::Rising && bStandFinished)
	{
		if (!TryExitSeat())
		{
			RestCharacter->GetCharacterMovement()->StopMovementImmediately();
			RestCharacter->GetCharacterMovement()->DisableMovement();
			if (!IsSessionCurrent())
			{
				return;
			}
			Phase = EPhase::Waiting;
			bStandFinished = false;
			PlayMontage(RestAction->GetSeatedLoopMontage());
			UE_LOG(LogTer, Warning, TEXT("Rest '%s': exit became blocked; retry after clearing the approach."),
				*GetNameSafe(RestPoint.Get()));
			NotifyRestMenuReady();
			return;
		}

		if (IsSessionCurrent() && CurrentActorInfo && CurrentActorInfo->IsNetAuthority())
		{
			ATerPlayerState* PlayerState = Cast<ATerPlayerState>(RestASC->GetOwnerActor());
			if (PlayerState)
			{
				PlayerState->SettleAbilitySystem();
			}
			else
			{
				UE_LOG(LogTer, Warning, TEXT("Rest '%s': ASC settlement requires a player state owner."),
					*GetNameSafe(RestPoint.Get()));
			}
		}
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UTerGameplayAbility_Rest::NotifyRestMenuReady()
{
	if (Phase == EPhase::Waiting && bExitInputEnabled && IsSessionCurrent())
	{
		BroadcastPresentation(ETerRestPresentationEvent::MenuReady);
	}
}

void UTerGameplayAbility_Rest::BroadcastPresentation(ETerRestPresentationEvent Event, float Duration)
{
	UGameInstance* GameInstance = RestWorld.IsValid() ? RestWorld->GetGameInstance() : nullptr;
	UGameplayMessageSubsystem* Messages = GameInstance ? GameInstance->GetSubsystem<UGameplayMessageSubsystem>() : nullptr;
	if (!Messages)
	{
		return;
	}
	FTerRestPresentationMessage Message;
	Message.PlayerState = RestASC.IsValid() ? Cast<ATerPlayerState>(RestASC->GetOwnerActor()) : nullptr;
	Message.Character = RestCharacter.Get();
	Message.RestPoint = RestPoint.Get();
	Message.Session = this;
	Message.Event = Event;
	Message.FallbackDuration = Duration;
	Message.bExternalPresentation = bSeatedStart && !bExitInputEnabled;
	Messages->BroadcastMessage(TerPlayerTags::Message_Rest_Presentation, Message);
}

void UTerGameplayAbility_Rest::HandleCoverTimeout()
{
	UE_LOG(LogTer, Warning, TEXT("Rest '%s': no fog-covered signal; using authored cover timeout."), *GetNameSafe(RestPoint.Get()));
	NotifyFogCovered();
}

void UTerGameplayAbility_Rest::HandleRevealTimeout()
{
	UE_LOG(LogTer, Warning, TEXT("Rest '%s': no fog-revealed signal; using authored reveal timeout."), *GetNameSafe(RestPoint.Get()));
	NotifyFogRevealed();
}

void UTerGameplayAbility_Rest::HandleMontageInterrupted()
{
	Abort();
}

void UTerGameplayAbility_Rest::HandleDamaged(FGameplayEventData Payload)
{
	Abort();
}

void UTerGameplayAbility_Rest::HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	Abort();
}

void UTerGameplayAbility_Rest::HandleInvalidState(FGameplayTag Tag, int32 Count)
{
	if (Count > 0)
	{
		Abort();
	}
}

void UTerGameplayAbility_Rest::Abort()
{
	if (IsActive() && !bEnding)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_Rest::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bEnding || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	bEnding = true;
	ClearPlayerWorldStreamingWait();
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>() : nullptr)
	{
		Streaming->OnRestorationFinished.Remove(WorldRestoreHandle);
	}
	WorldRestoreHandle.Reset();
	bWaitingForWorldRestore = false;
	if (UWorld* World = RestWorld.Get())
	{
		World->GetTimerManager().ClearTimer(FogTimer);
	}
	if (UAbilitySystemComponent* ASC = RestASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeadHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).Remove(ReactingHandle);
	}
	StopRestMontage();
	ReleaseMotionWarping();
	if (AActor* Target = RestPoint.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
	}
	if (ATerCharacter* Character = RestCharacter.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		const UAbilitySystemComponent* ASC = RestASC.Get();
		const UWorld* World = Character->GetWorld();
		const bool bCanRelocate = bSeatCollisionActive && IsValid(Character) && !Character->IsActorBeingDestroyed()
			&& World && !World->bIsTearingDown && ASC && ASC->GetAvatarActor() == Character
			&& Character->GetController() && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
		const bool bCompletedStand = !bWasCancelled && Phase == EPhase::Rising && bStandFinished;
		if (bCanRelocate && bCompletedStand)
		{
			if (UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement())
			{
				Movement->DeferActorCollisionRestore(AddedCollisionIgnores);
				AddedCollisionIgnores.Reset();
				bSeatCollisionActive = false;
			}
		}
		else if (bCanRelocate && !TryExitSeat(true))
		{
			UE_LOG(LogTer, Warning, TEXT("Rest '%s': forced cancellation has no clear exit; restoring collision for depenetration."),
				*GetNameSafe(RestPoint.Get()));
		}
		if (bMovementLocked)
		{
			Character->bUseControllerRotationYaw = bPreviousControllerYaw;
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			if ((Movement->MovementMode == MOVE_None || Movement->MovementMode == MOVE_Flying)
				&& ASC && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				Movement->StopMovementImmediately();
				Movement->SetMovementMode(static_cast<EMovementMode>(PreviousMovementMode), PreviousCustomMode);
			}
		}
	}
	ReleaseSeatCollision();
	if (bFogActive && bWasCancelled)
	{
		BroadcastPresentation(ETerRestPresentationEvent::Aborted);
	}
	bFogActive = false;
	if (bRestStartedSent)
	{
		bRestStartedSent = false;
		BroadcastPresentation(ETerRestPresentationEvent::RestEnded);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	RestAction = nullptr;
	RestCharacter.Reset();
	RestPoint.Reset();
	RestASC.Reset();
	RestWorld.Reset();
}
