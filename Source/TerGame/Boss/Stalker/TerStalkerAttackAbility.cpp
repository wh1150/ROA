#include "Boss/Stalker/TerStalkerAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossMovementSafety.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "TimerManager.h"

void UStalkerAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!bResumingAttack && !RepositionOptions.IsEmpty())
	{
		SavedHandle = Handle;
		SavedActorInfo = ActorInfo;
		SavedActivationInfo = ActivationInfo;
		bHasSavedTrigger = TriggerEventData != nullptr;
		SavedTrigger = TriggerEventData ? *TriggerEventData : FGameplayEventData();
		if (TryStartReposition(ActorInfo)) { return; }
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

bool UStalkerAttackAbility::TryStartReposition(const FGameplayAbilityActorInfo* ActorInfo)
{
	ABossBaseCharacter* Boss = ActorInfo ? Cast<ABossBaseCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || !Boss->GetCharacterMovement()->IsMovingOnGround()) { return false; }

	const FVector Location = Boss->GetActorLocation();
	const FVector ToBoss = (Location - AI->TargetActor->GetActorLocation()).GetSafeNormal2D();
	const float Distance = FVector::Dist2D(Location, AI->TargetActor->GetActorLocation());
	const FStalkerRepositionOption* Option = RepositionOptions.FindByPredicate([Distance](const FStalkerRepositionOption& O)
	{
		return Distance >= O.MinTargetDistance && Distance <= O.MaxTargetDistance;
	});
	if (!Option || ToBoss.IsNearlyZero() || FMath::Abs(Option->TargetDistance - Distance) <= RepositionTolerance) { return false; }

	// 거리 성분(물러남/다가감)과 옆 성분을 섞는다. 옆은 무작위 쪽부터, 막혔으면 반대쪽, 그래도 막히면 곧장 간다.
	const bool bAway = Option->TargetDistance > Distance;
	const FVector Radial = bAway ? ToBoss : -ToBoss;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, ToBoss);
	const float RadialPart = FMath::Sqrt(FMath::Max(0.0f, 1.0f - FMath::Square(Option->StrafeRatio)));
	const float Needed = FMath::Abs(Option->TargetDistance - Distance);
	const float RadialSpeed = Option->Speed * RadialPart;
	const float Duration = RadialSpeed > KINDA_SMALL_NUMBER ? FMath::Min(Option->MaxDuration, Needed / RadialSpeed) : Option->MaxDuration;
	// 몽타주에 루트 모션이 있으면(빠른 이동) 애니메이션이 직접 몸을 옮긴다. 발이 땅을 디딘 채 움직이도록 일정 힘을 쓰지 않고,
	// 필요한 거리에 맞춰 루트 모션 배율만 조절한다. 방향은 애니메이션이 정한다(옆 섞기 없음).
	const bool bRootMotion = Option->Montage && Option->Montage->HasRootMotion();
	float RootScale = 1.0f;
	FVector Direction = FVector::ZeroVector;
	if (bRootMotion)
	{
		const FVector Authored = Boss->GetMesh()->GetComponentTransform().TransformVector(
			Option->Montage->ExtractRootMotionFromTrackRange(0.0f, Option->Montage->GetPlayLength(), FAnimExtractContext()).GetTranslation());
		const float AuthoredDistance = Authored.Size2D();
		if (AuthoredDistance < 1.0f) { return false; }
		RootScale = FMath::Clamp(Needed / AuthoredDistance, RepositionRootMotionScaleRange.X, RepositionRootMotionScaleRange.Y);
		Direction = Authored.GetSafeNormal2D();
		if (!BossMovementSafety::GroundPath(Boss, Location, Location + Direction * AuthoredDistance * RootScale)) { return false; }
	}
	else
	{
		const float Sign = FMath::RandBool() ? 1.0f : -1.0f;
		const float Ratios[3][2] = {{Option->StrafeRatio, Sign}, {Option->StrafeRatio, -Sign}, {0.0f, 1.0f}};
		for (const auto& R : Ratios)
		{
			const FVector Candidate = (Radial * FMath::Sqrt(FMath::Max(0.0f, 1.0f - R[0] * R[0])) + Side * (R[0] * R[1])).GetSafeNormal2D();
			const float Length = Option->Speed * (R[0] > 0.0f ? Duration : Needed / Option->Speed);
			if (BossMovementSafety::GroundPath(Boss, Location, Location + Candidate * Length))
			{
				Direction = Candidate;
				break;
			}
		}
		if (Direction.IsNearlyZero()) { return false; }
	}

	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	bSavedOrientToMovement = Movement->bOrientRotationToMovement;
	bSavedControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bSavedControllerYaw = Boss->bUseControllerRotationYaw;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	AI->StopMovement();
	Movement->StopMovementImmediately();

	bRepositioning = true;
	bMovingAway = bAway;
	bRepositionRadial = RadialPart > 0.3f;
	RepositionGoal = Option->TargetDistance;
	RepositionElapsed = 0.0f;
	RepositionDuration = FMath::Min(Option->MaxDuration, Duration + 0.25f);
	bRootMotionReposition = bRootMotion;
	if (bRootMotion)
	{
		SavedRootMotionScale = Boss->GetAnimRootMotionTranslationScale();
		Boss->SetAnimRootMotionTranslationScale(RootScale);
	}
	else
	{
		RepositionTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("StalkerReposition"),
			Direction, Option->Speed, -1.0f, false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
		RepositionTask->ReadyForActivation();
	}
	RepositionMontage = Option->Montage;
	if (UAnimInstance* Anim = RepositionMontage ? Boss->GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->Montage_Play(RepositionMontage);
	}
	AI->DecisionReason = bAway ? TEXT("Stalker reposition: backing off") : TEXT("Stalker reposition: closing in");
	const int32 Serial = ++RepositionSerial;
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickReposition, Serial));
	return true;
}

void UStalkerAttackAbility::TickReposition(int32 Serial)
{
	if (!bRepositioning || Serial != RepositionSerial || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		FinishReposition();
		return;
	}
	const float DeltaSeconds = Boss->GetWorld()->GetDeltaSeconds();
	RepositionElapsed += DeltaSeconds;

	// 걷는 동안 타겟을 계속 바라본다(뒷걸음/옆걸음).
	const FVector ToTarget = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
	FRotator Rotation = Boss->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, ToTarget.Rotation().Yaw, RepositionTurnSpeed * DeltaSeconds);
	Boss->SetActorRotation(Rotation);

	const float Distance = ToTarget.Size2D();
	bool bReached = bRepositionRadial && (bMovingAway ? Distance >= RepositionGoal - RepositionTolerance * 0.5f
		: Distance <= RepositionGoal + RepositionTolerance * 0.5f);
	bool bTimeUp = RepositionElapsed >= RepositionDuration;
	if (bRootMotionReposition)
	{
		// 루트 모션 이동은 몽타주가 끝(제동, 발 정리)까지 재생되어야 끝난다. 공격 몽타주로 블렌드되는 만큼 앞당긴다.
		UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance();
		bReached = false;
		bTimeUp = !Anim || !Anim->Montage_IsPlaying(RepositionMontage)
			|| Anim->Montage_GetPosition(RepositionMontage) >= RepositionMontage->GetPlayLength() - RepositionMontageBlendOut;
	}
	if (bReached || bTimeUp || !Boss->GetCharacterMovement()->IsMovingOnGround())
	{
		FinishReposition();
		return;
	}
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickReposition, Serial));
}

void UStalkerAttackAbility::StopRepositionMovement()
{
	bRepositioning = false;
	++RepositionSerial;
	if (RepositionTask)
	{
		RepositionTask->EndTask();
		RepositionTask = nullptr;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	if (bRootMotionReposition)
	{
		Boss->SetAnimRootMotionTranslationScale(SavedRootMotionScale);
		bRootMotionReposition = false;
	}
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->bOrientRotationToMovement = bSavedOrientToMovement;
	Movement->bUseControllerDesiredRotation = bSavedControllerDesiredRotation;
	Boss->bUseControllerRotationYaw = bSavedControllerYaw;
	if (UAnimInstance* Anim = RepositionMontage ? Boss->GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->Montage_Stop(RepositionMontageBlendOut, RepositionMontage);
	}
	RepositionMontage = nullptr;
}

void UStalkerAttackAbility::FinishReposition()
{
	StopRepositionMovement();
	if (!IsActive()) { return; }
	// 원래 공격 흐름(파생 GA 포함)을 처음부터 시작한다. 이동 정책은 위에서 되돌렸으므로 기반 GA가 원래 값을 저장한다.
	bResumingAttack = true;
	ActivateAbility(SavedHandle, SavedActorInfo, SavedActivationInfo, bHasSavedTrigger ? &SavedTrigger : nullptr);
	bResumingAttack = false;
}

void UStalkerAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bRepositioning) { StopRepositionMovement(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
