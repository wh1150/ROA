#include "Boss/Stalker/TerStalkerParryRushAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NativeGameplayTags.h"
#include "TimerManager.h"

namespace StalkerParryRushPrivate
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Event_SlowCheck, "Boss.Event.ParryRush.SlowCheck");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Event_SlowEnd, "Boss.Event.ParryRush.SlowEnd");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Event_Branch, "Boss.Event.ParryRush.Branch");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Event_ChaseBegin, "Boss.Event.ParryRush.ChaseBegin");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Event_ChaseEnd, "Boss.Event.ParryRush.ChaseEnd");
}

UStalkerParryRushAbility::UStalkerParryRushAbility()
{
	SlowCheckEvent = StalkerParryRushPrivate::Event_SlowCheck;
	SlowEndEvent = StalkerParryRushPrivate::Event_SlowEnd;
	BranchEvent = StalkerParryRushPrivate::Event_Branch;
	ChaseBeginEvent = StalkerParryRushPrivate::Event_ChaseBegin;
	ChaseEndEvent = StalkerParryRushPrivate::Event_ChaseEnd;
}

void UStalkerParryRushAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ParryCount = 0;
	StopSlow();
	// 이 패턴 동안 메시가 Pawn을 막지 않게 한다: 개시타/휩쓸기가 플레이어를 2 m가량 밀어내 연타가 닿지 않았다.
	// 몸통 캡슐은 그대로 막는다. EndAbility에서 되돌린다.
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr); Boss && !bMeshPawnSaved)
	{
		SavedMeshPawnResponse = Boss->GetMesh()->GetCollisionResponseToChannel(ECC_Pawn);
		Boss->GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		bMeshPawnSaved = true;
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UStalkerParryRushAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	StopSlow();
	StopChase();
	if (bMeshPawnSaved)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr))
		{
			Boss->GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, SavedMeshPawnResponse);
		}
		bMeshPawnSaved = false;
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

AActor* UStalkerParryRushAbility::GetTarget() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	return AI && IsValid(AI->TargetActor) ? AI->TargetActor.Get() : nullptr;
}

void UStalkerParryRushAbility::StartSlow(AActor* Target)
{
	UTerTimeControlSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UTerTimeControlSubsystem>() : nullptr;
	if (!Time || SlowHandle.IsValid()) { return; }
	FRichCurve Curve;
	Curve.AddKey(0.0f, SlowMultiplier);
	Curve.AddKey(1.0f, SlowMultiplier);
	// 타겟(플레이어)만 바로 정상 속도: 불릿타임과 같은 체감으로 연타를 하나씩 패링한다.
	SlowHandle = Time->RequestSlowMotion(Curve, MaxSlowDuration, 1, Target, 0.0f);
}

void UStalkerParryRushAbility::StopSlow()
{
	if (!SlowHandle.IsValid()) { return; }
	if (UTerTimeControlSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UTerTimeControlSubsystem>() : nullptr)
	{
		Time->CancelSlowMotion(SlowHandle);
	}
	SlowHandle.Invalidate();
}

void UStalkerParryRushAbility::TickChase()
{
	if (!bChasing || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const AActor* Target = GetTarget();
	UWorld* World = GetWorld();
	if (!Boss || !Target || !World || Boss->IsDead() || Boss->IsStaggered())
	{
		StopChase();
		return;
	}
	const float DeltaSeconds = World->GetDeltaSeconds();
	const FVector ToTarget = Target->GetActorLocation() - Boss->GetActorLocation();
	FRotator Rotation = Boss->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, ToTarget.Rotation().Yaw, ChaseTurnSpeed * DeltaSeconds);
	Boss->SetActorRotation(Rotation);
	const float MaxSpeed = Boss->GetCharacterMovement()->GetMaxSpeed();
	if (ToTarget.Size2D() > ChaseStopDistance && MaxSpeed > UE_KINDA_SMALL_NUMBER)
	{
		Boss->AddMovementInput(ToTarget.GetSafeNormal2D(), FMath::Clamp(ChaseSpeed / MaxSpeed, 0.0f, 1.0f));
	}
	ChaseTimer = World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UStalkerParryRushAbility::TickChase));
}

void UStalkerParryRushAbility::StopChase()
{
	bChasing = false;
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(ChaseTimer); }
}

void UStalkerParryRushAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	if (ChaseBeginEvent.IsValid() && EventData.EventTag == ChaseBeginEvent)
	{
		if (!bChasing)
		{
			bChasing = true;
			TickChase();
		}
	}
	else if (ChaseEndEvent.IsValid() && EventData.EventTag == ChaseEndEvent)
	{
		StopChase();
	}
	else if (SlowCheckEvent.IsValid() && EventData.EventTag == SlowCheckEvent)
	{
		AActor* Target = GetTarget();
		const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (TargetASC && TargetASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_JustDodge))
		{
			StartSlow(Target);
		}
	}
	else if (SlowEndEvent.IsValid() && EventData.EventTag == SlowEndEvent)
	{
		StopSlow();
	}
	else if (BranchEvent.IsValid() && EventData.EventTag == BranchEvent && SlowHandle.IsValid() && ParryCount >= RequiredParries)
	{
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
		UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
		UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		if (Montage && Montage->IsValidSectionName(BrokenSection))
		{
			Anim->Montage_SetNextSection(AttackSection, BrokenSection, Montage);
		}
	}
}

bool UStalkerParryRushAbility::ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId)
{
	// 바닥 등 타겟이 아닌 접촉은 세지 않는다(집게 판정이 바닥에도 닿는다).
	if (HitId.ToString().StartsWith(ParryHitIdPrefix) && Hit.GetActor() && Hit.GetActor() == GetTarget())
	{
		// 판정이 닿는 순간 패링 판정 중이면 패링으로 센다. 그 밖(맞음, 일반 가드, 회피)이면 슬로우를 푼다.
		const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Hit.GetActor());
		if (TargetASC && TargetASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard))
		{
			++ParryCount;
		}
		else
		{
			StopSlow();
		}
	}
	return Super::ShouldProcessAttackTraceHit(Hit, HitId);
}
