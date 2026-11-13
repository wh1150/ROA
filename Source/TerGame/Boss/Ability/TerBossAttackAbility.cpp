#include "Boss/Ability/TerBossAttackAbility.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Data/TerCombatReactionTypes.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionJumpForce.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "MotionWarpingComponent.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"

UBossAttackAbility::UBossAttackAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationOwnedTags.AddTag(BossGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Staggered);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Dead);
}

void UBossAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(ActorInfo->AvatarActor.Get());
	if (!Boss || !AttackMontage)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	FString FailureReason;
	if (!BuildMovementPlan(Boss, AI ? AI->TargetActor.Get() : nullptr, Pattern, MovementPlan, FailureReason))
	{
		FailSpatialMovement(*FailureReason);
		return;
	}
	// GAS의 Commit은 비용/쿨다운 확정이다. 애니메이션 방향 확정 Notify와 별개다.
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (Boss->PoiseComponent)
	{
		PatternHyperArmorComponent = Boss->PoiseComponent;
		PatternHyperArmorHandle = Boss->PoiseComponent->AddAttackHyperArmor(PatternHyperArmorMultiplier);
	}
	bGuardableWindowOpen = false;
	bWindupApproachFinished = false;
	WindupApproachTravelled = 0.0f;
	LastWindupApproachLocation = Boss->GetActorLocation();
	TrackingWindowIndex = 0;
	Boss->ResetTrackingAimOffset();

	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	bPreviousOrientRotationToMovement = Movement->bOrientRotationToMovement;
	bPreviousUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bPreviousUseControllerRotationYaw = Boss->bUseControllerRotationYaw;
	bMovementPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	if (AI) { AI->StopMovement(); }
	Movement->StopMovementImmediately();
	Boss->ConfigureAttackTracking(TrackingTurnSpeed, TrackingMaxAngle);

	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Boss.Event")), nullptr, false, false);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::OnGameplayEvent);
	EventTask->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* CombatEventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Ter.Combat.Event")), nullptr, false, false);
	CombatEventTask->EventReceived.AddDynamic(this, &ThisClass::OnGameplayEvent);
	CombatEventTask->ReadyForActivation();
	if (MovementPlan.bIndependentLeap)
	{
		bLeapMontage = true;
		PrepareLeapParams = MovementPlan.Leap;
		PrepareDirection = MovementPlan.Direction;
		PlayPatternMontage(AttackMontage, false);
		return;
	}
	if (PrepareOptions.IsValidIndex(MovementPlan.PrepareOptionIndex))
	{
		const FBossPrepareOption* Option = &PrepareOptions[MovementPlan.PrepareOptionIndex];
		// 방향 정렬을 기다리지 않고 출발한다. 웅크림~체공 동안 타겟 쪽으로 돌고, 도약 방향은 이륙 때 다시 맞춘다.
		bLeapMontage = true;
		bPrepareToTarget = true;
		PrepareMove = Option->Move;
		PrepareTargetDistance = Option->TargetDistance;
		PrepareLeapParams = MovementPlan.Leap;
		PrepareDirection = MovementPlan.Direction;
		PlayPatternMontage(Option->Montage, true);
		Boss->ConfigureAttackTracking(PrepareTurnSpeed, 180.0f);
		Boss->SetAttackTracking(true);
		return;
	}
	if (MovementPlan.bLegacyPreparation) { PlayPatternMontage(PreparationMontage, true); }
	else { StartAttackMontage(); }
}

bool UBossAttackAbility::CanExecuteInSpace(const ABossBaseCharacter* Boss, const AActor* Target,
	const UBossPatternData* Pattern, FString& FailureReason) const
{
	FBossMovementPlan Plan;
	return BuildMovementPlan(Boss, Target, Pattern, Plan, FailureReason);
}

bool UBossAttackAbility::BuildMovementPlan(const ABossBaseCharacter* Boss, const AActor* Target,
	const UBossPatternData* Pattern, FBossMovementPlan& OutPlan, FString& FailureReason) const
{
	OutPlan = FBossMovementPlan();
	FailureReason.Reset();
	if (!Boss || !IsValid(Target) || !Pattern || !AttackMontage || !Boss->GetCharacterMovement()->IsMovingOnGround())
	{
		FailureReason = TEXT("Movement requires a grounded boss and a valid target/pattern");
		return false;
	}
	OutPlan.Start = OutPlan.Landing = Boss->GetActorLocation();
	const FVector Offset = Target->GetActorLocation() - OutPlan.Start;
	if (Pattern->Purpose == EBossPatternPurpose::Reposition && RepositionMoveDistance > 0.0f)
	{
		OutPlan.bIndependentLeap = true;
		OutPlan.Leap = BossPrepareMovement::FromDistance(RepositionMove, RepositionMoveDistance);
		OutPlan.Direction = Boss->GetActorForwardVector().GetSafeNormal2D()
			* (BossPrepareMovement::IsBackward(RepositionMove) ? -1.0f : 1.0f);
		if (BossMovementSafety::LeapPath(Boss, OutPlan.Start, OutPlan.Direction, OutPlan.Leap, OutPlan.Landing)) { return true; }
	}
	else
	{
		if (const FBossPrepareOption* Option = FindPrepareOption(Offset.Size2D()))
		{
			OutPlan.Direction = Offset.GetSafeNormal2D();
			if (OutPlan.Direction.IsNearlyZero()) { OutPlan.Direction = Boss->GetActorForwardVector().GetSafeNormal2D(); }
			if (BossPrepareMovement::IsBackward(Option->Move)) { OutPlan.Direction *= -1.0f; }
			OutPlan.Leap = BossPrepareMovement::ToTarget(Option->Move, Offset.Size2D(), Option->TargetDistance);
			if (BossMovementSafety::LeapPath(Boss, OutPlan.Start, OutPlan.Direction, OutPlan.Leap, OutPlan.Landing)
				&& CanAttackFrom(Boss, Target, Pattern, OutPlan.Landing))
			{
				OutPlan.PrepareOptionIndex = static_cast<int32>(Option - PrepareOptions.GetData());
				return true;
			}
		}
		// 준비 공간이 없어도 현재 위치에서 본 공격이 성립하는 경우만 생략한다.
		OutPlan.PrepareOptionIndex = INDEX_NONE;
		OutPlan.Landing = OutPlan.Start;
		if (CanAttackFrom(Boss, Target, Pattern, OutPlan.Start))
		{
			OutPlan.bLegacyPreparation = UsesPreparation() && PreparationMontage && Offset.Size2D() <= PreparationMaxTargetDistance
				&& BossMovementSafety::MontagePath(Boss, PreparationMontage, OutPlan.Start, Boss->GetActorQuat())
				&& BossMovementSafety::GroundPath(Boss, OutPlan.Start, OutPlan.Start
					+ Boss->GetActorRotation().RotateVector(PreparationMovementDirection).GetSafeNormal2D()
					* PreparationMovementSpeed * PreparationMontage->GetPlayLength());
			return true;
		}
	}
	FailureReason = TEXT("No clear preparation/attack path or valid landing");
	return false;
}

bool UBossAttackAbility::CanAttackFrom(const ABossBaseCharacter* Boss, const AActor* Target,
	const UBossPatternData* Pattern, const FVector& Start) const
{
	const FVector Offset = Target->GetActorLocation() - Start;
	const float Distance = Offset.Size2D();
	const bool bInRange = Pattern->IsInExecutionRange(Distance);
	if (!bInRange && !CanWindupApproachAtDistance(Pattern, Distance)) { return false; }
	if (!bInRange && !BossMovementSafety::GroundPath(Boss, Start, Start + Offset.GetSafeNormal2D()
		* FMath::Min(WindupApproachMaxDistance, FMath::Max(0.0f, Distance - WindupApproachStopDistance)))) { return false; }
	if (Pattern->Purpose == EBossPatternPurpose::Reposition)
	{
		const float Angle = FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw);
		return BossMovementSafety::MontagePath(Boss, SelectAttackMontage(Angle), Start, Boss->GetActorQuat());
	}
	return true;
}

void UBossAttackAbility::FailSpatialMovement(const TCHAR* Reason)
{
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
		Boss->PatternSelector->RecordSpatialFailure(Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr);
		if (ABossAIController* AI = Cast<ABossAIController>(Boss->GetController())) { AI->DecisionReason = Reason; }
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UBossAttackAbility::UpdateMovementSafety(float DeltaSeconds)
{
	if (!IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	if (bGroundRootMotionBlocked)
	{
		Boss->SetAnimRootMotionTranslationScale(0.0f);
		return;
	}
	if (!PrepareJumpTask || !bLeapStarted)
	{
		UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance();
		if (!bLeapMontage && PlayingMontage && PlayingMontage->HasRootMotion() && Anim
			&& Boss->GetCharacterMovement()->IsMovingOnGround())
		{
			const float Time = Anim->Montage_GetPosition(PlayingMontage);
			const float End = FMath::Min(PlayingMontage->GetPlayLength(), Time + DeltaSeconds * Anim->Montage_GetPlayRate(PlayingMontage));
			FVector Delta = Boss->GetMesh()->GetComponentTransform().TransformVector(
				PlayingMontage->ExtractRootMotionFromTrackRange(Time, End, FAnimExtractContext(Time, true)).GetTranslation())
				* Boss->GetAnimRootMotionTranslationScale();
			Delta.Z = 0.0f;
			if (!Delta.IsNearlyZero() && !BossMovementSafety::GroundPath(Boss, Boss->GetActorLocation(), Boss->GetActorLocation() + Delta))
			{
				// 지상 공격은 이동만 중단한다. 회피로 거리가 벌어져도 타격과 후딜은 끝까지 재생한다.
				PreviousGroundRootScale = bWindupRootScaleSaved ? PreviousWindupRootScale : Boss->GetAnimRootMotionTranslationScale();
				bGroundRootMotionBlocked = true;
				Boss->SetAnimRootMotionTranslationScale(0.0f);
				if (ABossAIController* AI = Cast<ABossAIController>(Boss->GetController()))
				{
					AI->DecisionReason = TEXT("Ground attack movement blocked: continuing attack");
				}
			}
		}
		return;
	}
	const FVector Location = Boss->GetActorLocation();
	BlockedMovementTime = FVector::DistSquared(Location, LastMovementLocation) < 1.0f
		? BlockedMovementTime + DeltaSeconds : 0.0f;
	BlockedMovementFrames = BlockedMovementTime > 0.0f ? BlockedMovementFrames + 1 : 0;
	LastMovementLocation = Location;
	// 이륙 Notify 직후에는 MovementComponent가 아직 새 이동 소스를 적용하지 않았을 수 있다.
	if (BlockedMovementFrames >= 2 && BlockedMovementTime >= 0.2f) { FailSpatialMovement(TEXT("Preparation blocked: wait for landing")); }
}

bool UBossAttackAbility::CanPrepareAtDistance(float Distance) const
{
	return UsesPreparation() && (FindPrepareOption(Distance) || (PreparationMontage && Distance <= PreparationMaxTargetDistance));
}

bool UBossAttackAbility::CanWindupApproachAtDistance(const UBossPatternData* Pattern, float Distance) const
{
	if (!Pattern || Pattern->Purpose != EBossPatternPurpose::Attack || WindupApproachSpeed <= 0.0f
		|| WindupApproachMaxDistance <= 0.0f || !AttackMontage || !AttackMontage->HasRootMotion()) { return false; }
	return Distance > WindupApproachStopDistance
		&& Pattern->IsInExecutionRange(FMath::Max(WindupApproachStopDistance, Distance - WindupApproachMaxDistance));
}

void UBossAttackAbility::UpdateWindupApproach(float DeltaSeconds)
{
	// 최대 이동 0은 접근을 쓰지 않는 것으로 본다(선택 판정과 동일). 속도만 남아 루트 모션이 멈추지 않게 한다.
	if (!IsActive() || WindupApproachSpeed <= 0.0f || WindupApproachMaxDistance <= 0.0f || bPlayingPreparation || bLeapMontage
		|| bWindupApproachFinished) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Boss || !Anim || !PlayingMontage || !PlayingMontage->HasRootMotion()) { return; }
	if (!bWindupRootScaleSaved)
	{
		PreviousWindupRootScale = Boss->GetAnimRootMotionTranslationScale();
		bWindupRootScaleSaved = true;
		LastWindupApproachLocation = Boss->GetActorLocation();
	}
	WindupApproachTravelled += FVector::Dist2D(LastWindupApproachLocation, Boss->GetActorLocation());
	LastWindupApproachLocation = Boss->GetActorLocation();
	float Scale = 0.0f;
	if (AI && IsValid(AI->TargetActor) && Boss->IsTrackingAttackTarget()
		&& AttackPhase == EBossAttackPhase::Windup && !Boss->IsDead() && !Boss->IsStaggered() && DeltaSeconds > 0.0f)
	{
		const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
		const float Position = Anim->Montage_GetPosition(PlayingMontage);
		const float End = FMath::Min(PlayingMontage->GetPlayLength(), Position + DeltaSeconds * FMath::Max(0.0f, Anim->Montage_GetPlayRate(PlayingMontage)));
		const float RootDistance = Boss->GetMesh()->GetComponentTransform().TransformVector(
			PlayingMontage->ExtractRootMotionFromTrackRange(Position, End, FAnimExtractContext(Position, true)).GetTranslation()).Size2D();
		const float AllowedDistance = FMath::Min3(WindupApproachSpeed * DeltaSeconds,
			FMath::Max(0.0f, static_cast<float>(Offset.Size2D()) - WindupApproachStopDistance),
			FMath::Max(0.0f, WindupApproachMaxDistance - WindupApproachTravelled));
		// 먼저 몸을 돌린다. 옆/뒤 타겟을 향해 전진하거나 Root Motion을 확대하지 않는다.
		const float Facing = FMath::Max(0.0f, FVector::DotProduct(Boss->GetActorForwardVector(), Offset.GetSafeNormal2D()));
		const FVector Step = Boss->GetActorForwardVector() * AllowedDistance * Facing;
		if (RootDistance > UE_SMALL_NUMBER && BossMovementSafety::GroundPath(Boss, Boss->GetActorLocation(), Boss->GetActorLocation() + Step))
		{
			Scale = FMath::Min(PreviousWindupRootScale * WindupApproachMaxRootScale, AllowedDistance * Facing / RootDistance);
		}
	}
	Boss->SetAnimRootMotionTranslationScale(Scale);
}

namespace
{
	// AnimBP의 보폭 워핑 입력 변수(ChaseStrideScale, bChaseStrideActive)를 이름으로 찾아 갱신한다. 변수가 없으면 아무것도 하지 않는다.
	void PushChaseStride(const ABossBaseCharacter* Boss, float Scale, bool bActive)
	{
		UAnimInstance* Anim = Boss && Boss->GetMesh() ? Boss->GetMesh()->GetAnimInstance() : nullptr;
		if (!Anim) { return; }
		if (FProperty* ScaleProp = Anim->GetClass()->FindPropertyByName(TEXT("ChaseStrideScale")))
		{
			if (FDoubleProperty* D = CastField<FDoubleProperty>(ScaleProp)) { D->SetPropertyValue_InContainer(Anim, Scale); }
			else if (FFloatProperty* F = CastField<FFloatProperty>(ScaleProp)) { F->SetPropertyValue_InContainer(Anim, Scale); }
		}
		if (FBoolProperty* ActiveProp = CastField<FBoolProperty>(Anim->GetClass()->FindPropertyByName(TEXT("bChaseStrideActive"))))
		{
			ActiveProp->SetPropertyValue_InContainer(Anim, bActive);
		}
	}
}

void UBossAttackAbility::UpdateChaseWarp(float DeltaSeconds)
{
	if (!IsActive() || ChaseWarpTargetName.IsNone()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	// 보폭 배율이 디딤발이 땅에 있는 동안 갑자기 바뀌면 발이 미끄러지므로 변화 속도를 제한한다.
	// 구간 안: Modifier가 계획한 배율로 다가간다(막혀서 실제로 못 가면 실제 이동 비율 쪽으로).
	// 구간 밖: 1로 되돌린다. Stride Warping은 허벅지 기준으로 발을 늘리므로 배율이 1이 아닌 채로 루트가 멈추면
	// 골반이 움직일 때 발이 끌려간다.
	constexpr float StrideRate = 2.5f;
	constexpr float StrideReleaseRate = 2.0f;
	const bool bInWindow = GFrameCounter - Boss->ChaseStrideFrame <= 2;
	const FVector Location = Boss->GetActorLocation();
	if (bInWindow)
	{
		if (!bChaseStrideInWindow) { ChaseStrideMeasured = Boss->ChaseWarpPlannedScale; }
		const float AnimDistance = Boss->ChaseStrideAnimDistance * Boss->GetMesh()->GetComponentScale().X;
		if (AnimDistance > 0.5f)
		{
			const float Ratio = FMath::Clamp(static_cast<float>(FVector::Dist2D(Location, LastChaseLocation)) / AnimDistance, 0.1f, 1.6f);
			ChaseStrideMeasured = FMath::Lerp(ChaseStrideMeasured, Ratio, 0.2f);
		}
		const float Target = FMath::Min(Boss->ChaseWarpPlannedScale, ChaseStrideMeasured + 0.1f);
		ChaseStrideScale = FMath::FInterpConstantTo(ChaseStrideScale, Target, DeltaSeconds, StrideRate);
	}
	else
	{
		ChaseStrideScale = FMath::FInterpConstantTo(ChaseStrideScale, 1.0f, DeltaSeconds, StrideReleaseRate);
	}
	bChaseStrideInWindow = bInWindow;
	Boss->ChaseStrideAnimDistance = 0.0f;
	LastChaseLocation = Location;
	PushChaseStride(Boss, ChaseStrideScale, bInWindow || !FMath::IsNearlyEqual(ChaseStrideScale, 1.0f, 0.005f));
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !Boss->MotionWarping || !AI || !IsValid(AI->TargetActor)) { return; }
	// 타격이 타겟에 닿도록 타겟보다 StrikeDistance 앞을 디딤발 목표로 둔다. 거리 배율 제한은 Modifier가 한다.
	const FVector BossLocation = Boss->GetActorLocation();
	const FVector Offset = AI->TargetActor->GetActorLocation() - BossLocation;
	const FVector Goal = AI->TargetActor->GetActorLocation() - Offset.GetSafeNormal2D() * ChaseWarpStrikeDistance;
	Boss->MotionWarping->AddOrUpdateWarpTargetFromLocation(ChaseWarpTargetName, FVector(Goal.X, Goal.Y, BossLocation.Z));
}

void UBossAttackAbility::ResetWindupApproach()
{
	bWindupApproachFinished = false;
	WindupApproachTravelled = 0.0f;
	if (const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		LastWindupApproachLocation = Boss->GetActorLocation();
	}
}

void UBossAttackAbility::StopWindupApproach()
{
	bWindupApproachFinished = true;
	if (bWindupRootScaleSaved)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->SetAnimRootMotionTranslationScale(bGroundRootMotionBlocked ? 0.0f : PreviousWindupRootScale);
		}
		bWindupRootScaleSaved = false;
	}
}

const FBossPrepareOption* UBossAttackAbility::FindPrepareOption(float Distance) const
{
	if (!UsesPreparation()) { return nullptr; }
	for (const FBossPrepareOption& Option : PrepareOptions)
	{
		const float MoveDistance = BossPrepareMovement::IsBackward(Option.Move)
			? Option.TargetDistance - Distance : Distance - Option.TargetDistance;
		if (Option.Montage && !Option.Montage->HasRootMotion() && MoveDistance > 0.0f
			&& Distance >= Option.MinTargetDistance && Distance <= Option.MaxTargetDistance)
		{
			return &Option;
		}
	}
	return nullptr;
}

void UBossAttackAbility::StartPrepareLeap()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || !bLeapMontage || bLeapStarted || !PlayingMontage || PlayingMontage->HasRootMotion()) { return; }
	const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
	if (bPrepareToTarget && AI && IsValid(AI->TargetActor))
	{
		// 웅크리는 동안 타겟이 움직였으면 이륙 순간의 위치로 방향과 거리를 맞춘다. 몸은 체공 중에도 계속 타겟을 향해 돈다.
		const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
		if (!Offset.GetSafeNormal2D().IsNearlyZero())
		{
			PrepareLeapParams = BossPrepareMovement::ToTarget(PrepareMove, Offset.Size2D(), PrepareTargetDistance);
			PrepareDirection = Offset.GetSafeNormal2D() * (BossPrepareMovement::IsBackward(PrepareMove) ? -1.0f : 1.0f);
		}
	}
	else { Boss->SetAttackTracking(false); }
	FVector Landing;
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	if (!BossMovementSafety::LeapPath(Boss, Boss->GetActorLocation(), PrepareDirection, PrepareLeapParams, Landing)
		|| (bPrepareToTarget && (!AI || !IsValid(AI->TargetActor) || !Pattern
			|| !CanAttackFrom(Boss, AI->TargetActor, Pattern, Landing))))
	{
		FailSpatialMovement(TEXT("Preparation changed before lift-off"));
		return;
	}
	MovementPlan.Start = Boss->GetActorLocation();
	MovementPlan.Landing = Landing;
	LastMovementLocation = MovementPlan.Start;
	BlockedMovementTime = 0.0f;
	BlockedMovementFrames = 0;
	bLeapStarted = true;
	PrepareJumpTask = UAbilityTask_ApplyRootMotionJumpForce::ApplyRootMotionJumpForce(this, TEXT("BossPrepareLeap"),
		PrepareDirection.Rotation(), PrepareLeapParams.Distance, PrepareLeapParams.Height, PrepareLeapParams.Duration,
		0.8f, true, ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity, FVector::ZeroVector, 0.0f, nullptr, nullptr);
	PrepareJumpTask->OnFinish.AddDynamic(this, &ThisClass::OnPrepareLeapFinished);
	PrepareJumpTask->ReadyForActivation();
	if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance())
	{
		Anim->Montage_SetPlayRate(PlayingMontage, PrepareLeapParams.AnimAirSpan / PrepareLeapParams.Duration);
	}
	// 착지 없이 낙하하는 경우에도 Task와 공격 예약을 무기한 유지하지 않는다.
	GetWorld()->GetTimerManager().SetTimer(PrepareLeapTimeout, this, &ThisClass::OnPrepareLeapTimeout, PrepareLeapParams.Duration + 1.0f, false);
}

void UBossAttackAbility::StopPrepareLeap()
{
	GetWorld()->GetTimerManager().ClearTimer(PrepareLeapTimeout);
	if (PrepareJumpTask)
	{
		PrepareJumpTask->EndTask();
		PrepareJumpTask = nullptr;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
			Movement->Velocity = FVector(0, 0, Movement->IsMovingOnGround() ? 0.0f : FMath::Min(0.0f, Movement->Velocity.Z));
		}
	}
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance()) { Anim->Montage_SetPlayRate(PlayingMontage, 1.0f); }
	}
}

void UBossAttackAbility::OnPrepareLeapFinished()
{
	if (!IsActive() || !bLeapMontage) { return; }
	StopPrepareLeap();
	// LandedDelegate는 CharacterMovement가 Falling을 Walking으로 바꾸기 전에 호출된다.
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::FinishPrepareLanding);
}

void UBossAttackAbility::FinishPrepareLanding()
{
	if (!IsActive() || !bLeapMontage) { return; }
	const ABossBaseCharacter* Character = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Character || !Character->GetCharacterMovement()->IsMovingOnGround()
		|| FVector::Dist2D(Character->GetActorLocation(), MovementPlan.Landing) > 50.0f)
	{
		FailSpatialMovement(TEXT("Preparation did not reach its landing"));
		return;
	}
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->GetCharacterMovement()->StopMovementImmediately();
		if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance())
		{
			const FName Section = Anim->Montage_GetCurrentSection(PlayingMontage);
			if (Section == TEXT("Air") || Section == TEXT("Default")) { Anim->Montage_JumpToSection(TEXT("Land"), PlayingMontage); }
		}
	}
}

void UBossAttackAbility::OnPrepareLeapTimeout()
{
	FailSpatialMovement(TEXT("Preparation landing timed out"));
}

void UBossAttackAbility::PlayPatternMontage(UAnimMontage* Montage, bool bPreparation)
{
	bPlayingPreparation = bPreparation;
	PlayingMontage = Montage;
	AttackPhase = bPreparation ? EBossAttackPhase::Preparation : EBossAttackPhase::Windup;
	bDirectionCommitted = false;
	// WindupWindows는 첫 타부터 Notify가 추적을 소유한다. 원본 루트 이동/회전은 보존한다.
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->SetAttackTracking(RequiresAttackPreAlignment() && CanTrackAttackTarget());
	}

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage);
	if (bPreparation) { MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnPreparationCompleted); }
	else { MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted); }
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->ReadyForActivation();
}

UAnimMontage* UBossAttackAbility::SelectAttackMontage(float TargetAngle) const
{
	return AttackMontage;
}

void UBossAttackAbility::StartAttackMontage()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	const FVector Offset = AI && IsValid(AI->TargetActor) ? AI->TargetActor->GetActorLocation() - Boss->GetActorLocation() : FVector::ZeroVector;
	const float Angle = Boss ? FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw) : 0.0f;
	if (!Boss || Boss->IsDead() || Boss->IsStaggered()
		|| (AI && !IsValid(AI->TargetActor))
		|| (Pattern && AI && (!Boss->GetCharacterMovement()->IsMovingOnGround()
			|| !CanAttackFrom(Boss, AI->TargetActor, Pattern, Boss->GetActorLocation())))
		|| (Pattern && AI && ((!Pattern->IsInExecutionRange(Offset.Size2D()) && !CanWindupApproachAtDistance(Pattern, Offset.Size2D()))
			|| (Pattern->Purpose == EBossPatternPurpose::Attack && RequiresAttackPreAlignment() && FMath::Abs(Angle)
				> (Pattern->StartFacingTolerance >= 0.0f ? Pattern->StartFacingTolerance : AI->AttackFacingTolerance)))))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	Boss->AttackTrace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
	Boss->AttackTrace->OnTraceWindowChanged.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceWindow);
	Boss->AttackTrace->BeginAttack();
	// 준비 도약용 회전 설정을 본 공격의 추적 값으로 되돌린다.
	Boss->ConfigureAttackTracking(TrackingTurnSpeed, TrackingMaxAngle);
	PlayPatternMontage(SelectAttackMontage(Angle), false);
}

void UBossAttackAbility::HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride)
{
	if (IsActive() && !bEndingAttack && AttackPhase != EBossAttackPhase::Recovery && Hit.GetActor()
		&& ShouldProcessAttackTraceHit(Hit, HitId))
	{
		// Capture before BP runs; BP may end the trace and clear the active tag.
		const ABossBaseCharacter* TraceOwner = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
		const FGameplayTag AttackTag = TraceOwner && TraceOwner->AttackTrace
			? TraceOwner->AttackTrace->GetActiveAttackTag() : FGameplayTag();
		const FTerHitVFXRequest HitVFX = TraceOwner && TraceOwner->AttackTrace
			? TraceOwner->AttackTrace->GetHitVFX() : FTerHitVFXRequest();
		const TOptional<float> DamageOverride = TraceOwner && TraceOwner->AttackTrace
			? TraceOwner->AttackTrace->GetActiveDamageOverride() : TOptional<float>();
		const TOptional<float> PoiseDamageOverride = TraceOwner && TraceOwner->AttackTrace
			? TraceOwner->AttackTrace->GetActivePoiseDamageOverride() : TOptional<float>();
		OnAttackTraceHit(Hit, HitId, bCanBeGuarded, ReactionStageOverride);
		// BP may cancel the attack while resolving contact.
		if (!IsActive() || bEndingAttack) { return; }
		const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
		const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
		if (Pattern)
		{
			ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
			Params.Target = Hit.GetActor();
			Params.HitResult = Hit;
			Params.HitId = HitId;
			Params.AttackDirection = Boss ? Hit.GetActor()->GetActorLocation() - Boss->GetActorLocation() : FVector::ZeroVector;
			Params.bCanBeGuarded = bCanBeGuarded;
			Params.FixedDamage = DamageOverride.Get(Pattern->Damage);
			Params.PoiseDamage = PoiseDamageOverride.Get(Pattern->PoiseDamage);
			Params.ReactionStage = TerCombatReactionStages::ResolveOverride(ReactionStageOverride, Pattern->ReactionStage);
			Params.AttackTag = AttackTag;
			Params.HitVFX = HitVFX;
			Params.AttackVFXActor = Boss;
			FTerCombatHitDispatcher::Dispatch(Params);
		}
	}
}

void UBossAttackAbility::HandleAttackTraceWindow(bool bActive)
{
	if (IsActive() && !bEndingAttack && AttackPhase != EBossAttackPhase::Recovery)
	{
		if (!bTrackDuringAttackTrace) { LockAttackDirection(); }
		AttackPhase = bActive ? EBossAttackPhase::Active : EBossAttackPhase::FollowThrough;
		// 다음 타의 명시적 선딜만 새 조준을 열 수 있다. 특수 이동은 파생 클래스에서도 잠근다.
		if (!bTrackDuringAttackTrace) { bDirectionCommitted = bActive; }
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
		bGuardableWindowOpen = bActive && Boss && Boss->AttackTrace->IsCurrentTraceGuardable();
	}
}

void UBossAttackAbility::LockAttackDirection()
{
	StopWindupApproach();
	bDirectionCommitted = true;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->SetAttackTracking(false);
	}
}

bool UBossAttackAbility::CanTrackAttackTarget() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	return bTrackDuringWindup && !bPlayingPreparation && !bLeapMontage && !bDirectionCommitted
		&& PlayingMontage && Boss && !Boss->IsDead() && !Boss->IsStaggered()
		&& (bTrackDuringAttackTrace || !Boss->AttackTrace->IsTracing())
		&& (AttackPhase == EBossAttackPhase::Windup || AttackPhase == EBossAttackPhase::FollowThrough
			|| (bTrackDuringAttackTrace && AttackPhase == EBossAttackPhase::Active))
		&& (FacingPolicy == EBossAttackFacingPolicy::WindupWindows || !PlayingMontage->HasRootMotion());
}

void UBossAttackAbility::OnPreparationCompleted()
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bLeapMontage && (!bLeapStarted || !Boss || Boss->GetCharacterMovement()->IsFalling()))
	{
		OnMontageCancelled();
		return;
	}
	if (bLeapMontage && FVector::Dist2D(Boss->GetActorLocation(), MovementPlan.Landing) > 50.0f)
	{
		FailSpatialMovement(TEXT("Preparation ended short of its landing"));
		return;
	}
	StopPrepareLeap();
	bLeapMontage = false;
	bLeapStarted = false;
	bPrepareToTarget = false;
	StopPatternMovement();
	if (IsActive()) { StartAttackMontage(); }
}

void UBossAttackAbility::StartPatternMovement()
{
	StopPatternMovement();
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const float Speed = bPlayingPreparation ? PreparationMovementSpeed : MovementSpeed;
	const FVector LocalDirection = bPlayingPreparation ? PreparationMovementDirection : MovementDirection;
	// 루트 이동이 있는 클립과 수치 이동을 겹치지 않는다. 이동 방향은 구간 시작 때 확정한다.
	if (!Boss || bLeapMontage || Speed <= 0.0f || !PlayingMontage || PlayingMontage->HasRootMotion() || AttackPhase == EBossAttackPhase::Recovery) { return; }
	const FVector Direction = Boss->GetActorRotation().RotateVector(LocalDirection).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return; }
	MovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("BossPatternMovement"),
		Direction, Speed, -1.0f, false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
	MovementTask->ReadyForActivation();
}

void UBossAttackAbility::StopPatternMovement()
{
	if (MovementTask)
	{
		MovementTask->EndTask();
		MovementTask = nullptr;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

void UBossAttackAbility::OnGameplayEvent(FGameplayEventData EventData)
{
	if (!IsActive() || bEndingAttack) { return; }
	if (bLeapMontage && EventData.EventTag == BossGameplayTags::Event_Prepare_LiftOff) { StartPrepareLeap(); }
	if (bLeapMontage && EventData.EventTag == BossGameplayTags::Event_Prepare_Land)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance()) { Anim->Montage_SetPlayRate(PlayingMontage, 1.0f); }
		}
	}
	if (EventData.EventTag == BossGameplayTags::Event_Commit || EventData.EventTag == BossGameplayTags::Event_Recovery
		|| (EventData.EventTag == BossGameplayTags::Event_Tracking_End && !bTrackDuringAttackTrace))
	{
		LockAttackDirection();
	}
	else if (EventData.EventTag == BossGameplayTags::Event_Tracking_End)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo())) { Boss->SetAttackTracking(false); }
	}
	else if (EventData.EventTag == BossGameplayTags::Event_Tracking_Begin && CanTrackAttackTarget())
	{
		if (AttackPhase != EBossAttackPhase::Active) { AttackPhase = EBossAttackPhase::Windup; }
		if (bWindupApproachEveryWindow && bWindupApproachFinished)
		{
			bWindupApproachFinished = false;
			WindupApproachTravelled = 0.0f;
		}
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->SetAttackTracking(true);
			if (TrackingAimOffsets.IsValidIndex(TrackingWindowIndex)) { Boss->SetTrackingAimOffset(TrackingAimOffsets[TrackingWindowIndex]); }
		}
		++TrackingWindowIndex;
	}
	if (EventData.EventTag == BossGameplayTags::Event_Movement_Begin) { StartPatternMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_Movement_End) { StopPatternMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_Begin && !bPlayingPreparation
		&& AttackPhase != EBossAttackPhase::Recovery)
	{
		LockAttackDirection();
		AttackPhase = EBossAttackPhase::Active;
	}
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_End && !bPlayingPreparation
		&& AttackPhase != EBossAttackPhase::Recovery)
	{
		LockAttackDirection();
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && !Boss->AttackTrace->IsTracing())
		{
			AttackPhase = EBossAttackPhase::FollowThrough;
			bDirectionCommitted = false;
		}
	}
	if (EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		AttackPhase = EBossAttackPhase::Recovery;
		bGuardableWindowOpen = false;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo())) { Boss->AttackTrace->EndAttack(); }
		StopPatternMovement();
	}
	if (IsActive()) { HandleBossEvent(EventData); }
	if (IsActive()) { OnAttackEvent(EventData); }
}

void UBossAttackAbility::OnMontageCompleted()
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bLeapMontage && (!bLeapStarted || !Boss || Boss->GetCharacterMovement()->IsFalling()))
	{
		OnMontageCancelled();
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UBossAttackAbility::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UBossAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	bEndingAttack = true;
	if (UTerPoiseComponent* Poise = PatternHyperArmorComponent.Get())
	{
		Poise->RemoveAttackHyperArmor(PatternHyperArmorHandle);
	}
	PatternHyperArmorComponent.Reset();
	PatternHyperArmorHandle = FTerHyperArmorHandle();
	StopWindupApproach();
	if (ABossBaseCharacter* AimBoss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo())) { AimBoss->ResetTrackingAimOffset(); }
	if (!ChaseWarpTargetName.IsNone())
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && Boss->MotionWarping)
		{
			Boss->MotionWarping->RemoveWarpTarget(ChaseWarpTargetName);
			ChaseStrideScale = 1.0f;
			ChaseStrideMeasured = 1.0f;
			bChaseStrideInWindow = false;
			PushChaseStride(Boss, 1.0f, false);
		}
	}
	if (bGroundRootMotionBlocked)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->SetAnimRootMotionTranslationScale(PreviousGroundRootScale);
		}
		bGroundRootMotionBlocked = false;
	}
	StopPrepareLeap();
	bLeapMontage = false;
	bLeapStarted = false;
	bPrepareToTarget = false;
	StopPatternMovement();
	PlayingMontage = nullptr;
	bDirectionCommitted = false;
	AttackPhase = EBossAttackPhase::Inactive;
	bGuardableWindowOpen = false;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->AttackTrace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
		Boss->AttackTrace->OnTraceWindowChanged.RemoveDynamic(this, &ThisClass::HandleAttackTraceWindow);
		Boss->AttackTrace->EndAttack();
		Boss->SetAttackTracking(false);
		if (bMovementPolicySaved)
		{
			Boss->GetCharacterMovement()->bOrientRotationToMovement = bPreviousOrientRotationToMovement;
			Boss->GetCharacterMovement()->bUseControllerDesiredRotation = bPreviousUseControllerDesiredRotation;
			Boss->bUseControllerRotationYaw = bPreviousUseControllerRotationYaw;
		}
	}
	bMovementPolicySaved = false;
	OnAttackFinished(bWasCancelled);
	// Super가 Ability Task와 Montage를 정리하고 ActivationOwnedTags를 해제한다.
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	bEndingAttack = false;
}
