#include "Boss/Ability/TerBossDashAttackAbility.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

bool UBossDashAttackAbility::CanAttackFrom(const ABossBaseCharacter* Boss, const AActor* Target,
	const UBossPatternData* Pattern, const FVector& Start) const
{
	return Super::CanAttackFrom(Boss, Target, Pattern, Start) && DashDistance > 0.0f && DashSpeed > 0.0f;
}

bool UBossDashAttackAbility::CanTrackAttackTarget() const
{
	return DashDirection.IsNearlyZero() && Super::CanTrackAttackTarget();
}

void UBossDashAttackAbility::StartDash()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || AttackPhase == EBossAttackPhase::Preparation || AttackPhase == EBossAttackPhase::Recovery
		|| !AttackMontage || AttackMontage->HasRootMotion() || DashDistance <= 0.0f || DashSpeed <= 0.0f) { return; }
	StopDashMovement();
	LockAttackDirection();
	DashDirection = Boss->GetActorForwardVector().GetSafeNormal2D();
	SetPassThroughPlayers(true);
	DashMovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("BossDashMovement"),
		DashDirection, DashSpeed, DashDistance / DashSpeed, false, nullptr,
		ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity, FVector::ZeroVector, 0.0f, true);
	// Notify가 조금 늦더라도 거리 제한에 도달하면 바로 감속으로 이어간다.
	DashMovementTask->OnFinish.AddDynamic(this, &ThisClass::StartSlide);
	DashMovementTask->ReadyForActivation();
}

void UBossDashAttackAbility::StartSlide()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || bSliding || DashDirection.IsNearlyZero()) { return; }
	const float Speed = FMath::Max(0.0f, FVector::DotProduct(Boss->GetVelocity(), DashDirection));
	if (Speed <= UE_SMALL_NUMBER || SlideDuration <= 0.0f)
	{
		StopDashMovement();
		return;
	}
	// 착지 직전의 전방 속도를 유지한 채 이동 소스만 교체한다.
	StopDashMovement(false);
	LockAttackDirection();
	bSliding = true;
	SlideSpeedCurve = NewObject<UCurveFloat>(this);
	const FKeyHandle StartKey = SlideSpeedCurve->FloatCurve.AddKey(0.0f, 1.0f);
	const FKeyHandle EndKey = SlideSpeedCurve->FloatCurve.AddKey(1.0f, 0.0f);
	for (const FKeyHandle Key : { StartKey, EndKey })
	{
		SlideSpeedCurve->FloatCurve.SetKeyInterpMode(Key, RCIM_Cubic);
		SlideSpeedCurve->FloatCurve.SetKeyTangentMode(Key, RCTM_User);
		FRichCurveKey& CurveKey = SlideSpeedCurve->FloatCurve.GetKey(Key);
		CurveKey.ArriveTangent = CurveKey.LeaveTangent = 0.0f;
	}
	SlideSpeedCurve->FloatCurve.GetKey(StartKey).LeaveTangent = -2.4f;
	// 1 - 2.4t + 1.8t² - 0.4t³: 접촉 직후 강하게 제동하고 정지 직전은 완만하다.
	// 평균 속도 비율은 0.3. 속도 3000 * 0.625초 * 0.3 ≈ 563cm를 이동한다.
	DashMovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("BossSlideMovement"),
		DashDirection, Speed, SlideDuration, false, SlideSpeedCurve,
		ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
	DashMovementTask->ReadyForActivation();
}

void UBossDashAttackAbility::StopDashMovement(bool bStopVelocity)
{
	bSliding = false;
	if (DashMovementTask)
	{
		DashMovementTask->EndTask();
		DashMovementTask = nullptr;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && bStopVelocity)
		{
			UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
			Movement->Velocity = FVector(0, 0, Movement->IsMovingOnGround() ? 0.0f : FMath::Min(0.0f, Movement->Velocity.Z));
		}
	}
}

void UBossDashAttackAbility::SetPassThroughPlayers(bool bEnable)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bEnable && bPassThroughPlayers && Boss && PassThroughPawns.IsEmpty())
	{
		for (FConstPlayerControllerIterator It = Boss->GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr) { PassThroughPawns.Add(Pawn); }
		}
	}
	// 서로의 이동 스윕에서 상대 액터를 무시한다. 다시 켤 때 겹쳐 있으면 이동 컴포넌트가 밀어낸다.
	for (const TWeakObjectPtr<APawn>& Pawn : PassThroughPawns)
	{
		if (!Boss || !Pawn.IsValid()) { continue; }
		Boss->GetCapsuleComponent()->IgnoreActorWhenMoving(Pawn.Get(), bEnable);
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Pawn->GetRootComponent()))
		{
			Root->IgnoreActorWhenMoving(Boss, bEnable);
		}
	}
	if (!bEnable) { PassThroughPawns.Reset(); }
}

void UBossDashAttackAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag == BossGameplayTags::Event_Dash_Begin) { StartDash(); }
	// 착지 경계에서 Notify 순서가 바뀌어도 전진 속도를 끊지 않고 감속으로 전환한다.
	if (EventData.EventTag == BossGameplayTags::Event_Dash_End && !bSliding) { StartSlide(); }
	if (EventData.EventTag == BossGameplayTags::Event_Slide_Begin) { StartSlide(); }
	if (EventData.EventTag == BossGameplayTags::Event_Slide_End) { StopDashMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_Recovery && !bSliding) { StopDashMovement(); }
}

void UBossDashAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	StopDashMovement();
	SetPassThroughPlayers(false);
	DashDirection = FVector::ZeroVector;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
