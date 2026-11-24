#include "Boss/Stalker/TerStalkerJumpTurnAbility.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/Stalker/TerStalkerBossCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossPrepareMovement.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"

void UStalkerJumpTurnAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bAirborne) { Land(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

UAnimMontage* UStalkerJumpTurnAbility::SelectAttackMontage(float TargetAngle) const
{
	return RightTargetMontage && TargetAngle > 0.0f ? RightTargetMontage.Get() : Super::SelectAttackMontage(TargetAngle);
}

void UStalkerJumpTurnAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag == BossGameplayTags::Event_Prepare_LiftOff && !bAirborne) { LiftOff(); }
}

void UStalkerJumpTurnAbility::LiftOff()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	FlightMontage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	if (!Boss || !FlightMontage || !Boss->HasAuthority()) { return; }
	// 찍기가 끝났다. 도약 애니메이션(AnimLeg 1)이 모든 다리를 쥐도록 공격 다리를 놓아 준다.
	if (const AStalkerBossCharacter* Stalker = Cast<AStalkerBossCharacter>(Boss))
	{
		if (UTerGaitStateComponent* Gait = Stalker->GetGaitState(); Gait && Gait->GetAttackLeg() == LegIndex)
		{
			Gait->ClearAttackLeg();
		}
	}

	JumpStart = Boss->GetActorLocation();
	StartYaw = Boss->GetActorRotation().Yaw;
	LiftOffMeshTransform = Boss->GetMesh()->GetComponentTransform();
	LiftOffTime = Anim->Montage_GetPosition(FlightMontage);
	const FTransform Authored = FlightMontage->ExtractRootMotionFromTrackRange(LiftOffTime, LiftOffTime + AirTime,
		FAnimExtractContext(static_cast<double>(LiftOffTime), true));
	const FVector AuthoredMove = LiftOffMeshTransform.TransformVector(Authored.GetTranslation());
	const float AuthoredDistance = static_cast<float>(AuthoredMove.Size2D());
	const float AuthoredYaw = Authored.GetRotation().Rotator().Yaw;
	const FVector Direction = AuthoredDistance > 1.0f ? AuthoredMove.GetSafeNormal2D() : Boss->GetActorForwardVector().GetSafeNormal2D();

	// 애니메이션 방향 그대로 날아가되 착지점이 타겟에서 LandingDistance 떨어지도록 거리를 푼다.
	float Distance = AuthoredDistance;
	if (AI && IsValid(AI->TargetActor) && AuthoredDistance > 1.0f)
	{
		const FVector FromTarget = (JumpStart - AI->TargetActor->GetActorLocation()) * FVector(1.0, 1.0, 0.0);
		const float Along = static_cast<float>(FVector::DotProduct(FromTarget, Direction));
		const float Disc = Along * Along - static_cast<float>(FromTarget.SizeSquared()) + LandingDistance * LandingDistance;
		Distance = FMath::Clamp(-Along + FMath::Sqrt(FMath::Max(0.0f, Disc)),
			AuthoredDistance * DistanceScaleRange.X, AuthoredDistance * DistanceScaleRange.Y);
	}
	// 막혀 있으면 갈 수 있는 곳까지 줄인다.
	float Peak = 0.0f;
	for (int32 Step = 1; Step <= 8; ++Step)
	{
		const float Time = LiftOffTime + AirTime * Step / 8.0f;
		Peak = FMath::Max(Peak, static_cast<float>(LiftOffMeshTransform.TransformVector(FlightMontage->ExtractRootMotionFromTrackRange(
			LiftOffTime, Time, FAnimExtractContext(static_cast<double>(LiftOffTime), true)).GetTranslation()).Z));
	}
	FBossLeapParams Leap;
	Leap.Height = Peak;
	FVector Landing = JumpStart;
	for (float Try = Distance; Try >= 0.0f; Try -= 100.0f)
	{
		Leap.Distance = Try;
		if (BossMovementSafety::LeapPath(Boss, JumpStart, Direction, Leap, Landing)) { Distance = Try; break; }
		Landing = JumpStart;
		Distance = 0.0f;
	}
	DistanceScale = AuthoredDistance > 1.0f ? Distance / AuthoredDistance : 1.0f;

	// 착지점에서 타겟을 정면으로 보도록 공중 회전량을 맞춘다. 애니메이션과 같은 방향으로 돈다.
	YawScale = 1.0f;
	if (AI && IsValid(AI->TargetActor) && FMath::Abs(AuthoredYaw) > 1.0f)
	{
		const FVector ToTarget = AI->TargetActor->GetActorLocation() - (JumpStart + Direction * Distance);
		float Desired = FMath::FindDeltaAngleDegrees(StartYaw, static_cast<float>(ToTarget.Rotation().Yaw));
		if (Desired * AuthoredYaw < 0.0f && FMath::Abs(Desired) > 90.0f) { Desired += 360.0f * FMath::Sign(AuthoredYaw); }
		YawScale = FMath::Clamp(Desired / AuthoredYaw, YawScaleRange.X, YawScaleRange.Y);
	}

	bAirborne = true;
	Boss->SetAttackTracking(false);
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Movement->StopMovementImmediately();
	PreviousRootMotionPostConvert = Movement->ProcessRootMotionPostConvertToWorld;
	Movement->ProcessRootMotionPostConvertToWorld.BindUObject(this, &ThisClass::FlightRootMotion);
	Movement->SetMovementMode(MOVE_Flying);
#if ENABLE_DRAW_DEBUG
	if (bShowDebug)
	{
		const FVector End = JumpStart + Direction * Distance;
		DrawDebugLine(Boss->GetWorld(), JumpStart, End, FColor::Cyan, false, AirTime + 1.0f, 0, 6.0f);
		DrawDebugDirectionalArrow(Boss->GetWorld(), End, End + FRotator(0.0f, StartYaw + AuthoredYaw * YawScale, 0.0f).Vector() * 300.0f,
			80.0f, FColor::Orange, false, AirTime + 1.0f, 0, 6.0f);
	}
#endif
}

void UStalkerJumpTurnAbility::UpdateWindupApproach(float DeltaSeconds)
{
	Super::UpdateWindupApproach(DeltaSeconds);
	if (!bAirborne || !IsActive()) { return; }
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !Anim->Montage_IsPlaying(FlightMontage) || Anim->Montage_GetPosition(FlightMontage) >= LiftOffTime + AirTime)
	{
		Land();
	}
}

void UStalkerJumpTurnAbility::Land()
{
	bAirborne = false;
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	if (Movement->ProcessRootMotionPostConvertToWorld.IsBoundToObject(this))
	{
		Movement->ProcessRootMotionPostConvertToWorld = PreviousRootMotionPostConvert;
	}
	PreviousRootMotionPostConvert.Unbind();
	// 루트 모션이 착지 높이까지 내려와 있다. Falling이 바닥을 찾아 Walking으로 돌린다.
	Movement->SetMovementMode(MOVE_Falling);
}

FTransform UStalkerJumpTurnAbility::FlightRootMotion(const FTransform& RootMotion,
	UCharacterMovementComponent* Movement, float DeltaSeconds)
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !FlightMontage) { return RootMotion; }
	const float Position = FMath::Clamp(Anim->Montage_GetPosition(FlightMontage), LiftOffTime, LiftOffTime + AirTime);
	const FTransform Accumulated = FlightMontage->ExtractRootMotionFromTrackRange(LiftOffTime, Position,
		FAnimExtractContext(static_cast<double>(LiftOffTime), true));
	const FVector Move = LiftOffMeshTransform.TransformVector(Accumulated.GetTranslation());
	const FVector Goal = JumpStart + FVector(Move.X * DistanceScale, Move.Y * DistanceScale, Move.Z);
	const float GoalYaw = StartYaw + Accumulated.GetRotation().Rotator().Yaw * YawScale;
	FTransform Result;
	Result.SetTranslation(Goal - Boss->GetActorLocation());
	Result.SetRotation(FRotator(0.0f, FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, GoalYaw), 0.0f).Quaternion());
	return Result;
}
