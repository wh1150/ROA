#include "TerGameplayAbility_Dash.h"

#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Character/TerPresentationMesh.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif
#include "Perception/AISense_Hearing.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundTags.h"

UTerGameplayAbility_Dash::UTerGameplayAbility_Dash()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	// No dash out of a heavy guard until its CanMove notify (jump is already blocked by GuardStun).
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_HeavyGuard);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Guard);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_UseItem);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
}

bool UTerGameplayAbility_Dash::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const UTerPlayerCombatComponent* Combat = Character ? Character->GetPlayerCombatComponent() : nullptr;
	if (Combat && Combat->IsReacting() && !Combat->CanCancelReactionWithDash())
	{
		return false;
	}
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	const UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	const UTerCharacterMovementProfile* Data = Movement ? Movement->GetLocomotionData() : nullptr;
	return Movement && Movement->IsMovingOnGround() && !Movement->IsDashing() && Movement->GetDashCharges() > 0 &&
		Data && Data->DashSpeed > 0.0f && Data->DashDuration > 0.0f && Combo &&
		Combo->CanDash();
}

void UTerGameplayAbility_Dash::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo->AvatarActor.Get());
#if !UE_BUILD_SHIPPING
	UTerPlayerDebugComponent* Debug = Character ? Character->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
#endif
	UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	const UTerCharacterMovementProfile* Data = Movement ? Movement->GetLocomotionData() : nullptr;
	if (!Movement || !Combo || !Data || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			const TCHAR* Reason = !Movement ? TEXT("movement component missing") : !Combo ?
				TEXT("combo component missing") : !Data ? TEXT("movement data missing") : TEXT("ability commit failed");
			Debug->RecordEvent(FString::Printf(TEXT("Dash failed: %s"), Reason));
		}
#endif
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive())
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Dash failed: ended during setup"));
		}
#endif
		return;
	}
	FVector Direction = Movement->GetWorldMovementInput();
	if (Direction.IsNearlyZero())
	{
		Direction = Character->GetActorForwardVector();
	}
	if (!Combo->RequestDash())
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Dash failed: combo denied cancellation"));
		}
#endif
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive())
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Dash failed: ended during attack cancellation"));
		}
#endif
		return;
	}
	const float DashDuration = Data->DashDuration;
	if (!Movement->StartDash(Direction, Data->DashSpeed, DashDuration, Data->DashSpeedCurve))
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Dash failed: movement could not start dash"));
		}
#endif
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveMovement = Movement;
	Movement->OnDashFinished.AddUObject(this, &ThisClass::OnDashFinished);
	if (Data->DashSmokeEffect)
	{
		static const FName RootBone(TEXT("root"));
		USkeletalMeshComponent* Mesh = TerPresentationMesh::FindWithSocket(Character, RootBone);
		if (Mesh && Mesh->DoesSocketExist(RootBone))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Data->DashSmokeEffect,
				Mesh->GetSocketLocation(RootBone), Character->GetActorRotation(), FVector::OneVector,
				true, true, ENCPoolMethod::AutoRelease);
		}
	}
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		Sound->PlayAtLocation(TerSoundTags::Player_Dash, Character->GetActorLocation(), Character);
	}
	ActiveCombat = Character->GetPlayerCombatComponent();
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->StopHitRecoveryMontage();
		Combat->StopChargePush();
		if (Combat->CanCancelReactionWithDash())
		{
			Combat->FinishReaction();
		}
		Combat->BeginDodgeInvulnerability(DashDuration,
			Data->DashInvulnerabilityStartRatio, Data->DashInvulnerabilityEndRatio);
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::Dash, true);
	}
#if !UE_BUILD_SHIPPING
	if (Debug)
	{
		Debug->RecordEvent(TEXT("Dash started"));
	}
#endif
	BroadcastDashState(true);
	
	// 적 청각 처리에 사용
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		static const FName DashNoiseTag(TEXT("PlayerDash"));
		UAISense_Hearing::ReportNoiseEvent(Avatar, Avatar->GetActorLocation(), 1.f, Avatar, 0.f, DashNoiseTag);
	}
	if (!IsActive() || ActiveMovement.Get() != Movement)
	{
		return;
	}
	FTerScreenEffectRequest Request;
	Request.Instigator = Character;
	Request.Target = Character;
	Request.EntryTag = TerCameraTags::ScreenEffect_Player_Dash_Start;
	UTerScreenEffectFunctions::PlayScreenEffect(Request);
}

void UTerGameplayAbility_Dash::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	const bool bStarted = ActiveMovement.IsValid();
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->EndDodgeInvulnerability();
	}
#if !UE_BUILD_SHIPPING
	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UTerPlayerDebugComponent* Debug = Avatar ? Avatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	if (Debug && bStarted)
	{
		Debug->RecordEvent(bWasCancelled ? TEXT("Dash cancelled") : TEXT("Dash completed"));
	}
#endif
	if (UTerCharacterMovementComponent* Movement = ActiveMovement.Get())
	{
		Movement->OnDashFinished.RemoveAll(this);
		Movement->EndDash(!bWasCancelled);
	}
	ActiveMovement.Reset();
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::Dash, false);
	}
	ActiveCombat.Reset();
	AActor* EventOwner = ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr;
	FGameplayEventData EndEvent;
	EndEvent.Instigator = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	if (bStarted)
	{
		BroadcastDashState(false);
		// Only a dash that actually moved reports an end (D124/D125); failed activations stay silent.
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(EventOwner,
			bWasCancelled ? TerPlayerEventTags::Dash_Ended_Cancelled.GetTag() : TerPlayerEventTags::Dash_Ended_Completed.GetTag(), EndEvent);
	}
}

void UTerGameplayAbility_Dash::OnDashFinished()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGameplayAbility_Dash::BroadcastDashState(bool bStarted)
{
	if (!GetWorld() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerPlayerActionStateMessage Message;
	Message.Character = GetAvatarActorFromActorInfo();
	Message.PreviousState = bStarted ? FGameplayTag() : TerPlayerTags::State_Action_Dash;
	Message.State = bStarted ? TerPlayerTags::State_Action_Dash : FGameplayTag();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Player_ActionStateChanged, Message);
	if (bStarted && ActiveMovement.IsValid())
	{
		APawn* Pawn = Cast<APawn>(Message.Character);
		const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
		if (Controller)
		{
			const FRotator CameraYaw(0.0, Controller->GetControlRotation().Yaw, 0.0);
			const FVector Local = CameraYaw.UnrotateVector(ActiveMovement->GetDashWorldDirection());
			FTerHUDMotionMessage Motion;
			Motion.Pawn = Pawn;
			Motion.Direction = FVector2D(Local.Y, Local.X);
			Motion.bDash = true;
			UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_HUD_Motion, Motion);
		}
	}
}
