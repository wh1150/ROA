#include "Boss/Stalker/TerStalkerBodySlamAbility.h"

#include "Animation/AnimInstance.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/TerBossPrepareMovement.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

void UStalkerBodySlamAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	// 공중에서 끊겨도 착지점에 내려놓고 걷기로 돌린다.
	if (bAirborne) { Land(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UStalkerBodySlamAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag == BossGameplayTags::Event_Prepare_LiftOff && !bAirborne) { LiftOff(); }
	else if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_Begin)
	{
		if (bAirborne) { Land(); }
		if (bApplyLandingSphereHit) { ApplyHit(); }
	}
}

FVector2D UStalkerBodySlamAbility::AirCurve(float Alpha) const
{
	const float S = 2.0f * Alpha - 1.0f;
	const float Shaped = FMath::Pow(FMath::Abs(S), AirPower);
	const float Hang = 0.5f + 0.5f * FMath::Sign(S) * Shaped;
	return FVector2D(ForwardEven * Alpha + (1.0f - ForwardEven) * Hang, 1.0f - Shaped);
}

void UStalkerBodySlamAbility::LiftOff()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Boss || !Anim || !Boss->HasAuthority()) { return; }
	// 웅크리는 동안 돌아 둔 정면으로 뛴다(Commit에서 방향이 잠겨 있다). 거리만 타겟에 맞춘다.
	const FVector Start = Boss->GetActorLocation();
	const FVector Direction = Boss->GetActorForwardVector().GetSafeNormal2D();
	float Distance = MinJumpDistance;
	if (AI && IsValid(AI->TargetActor))
	{
		const float ToTarget = static_cast<float>(FVector::DotProduct(AI->TargetActor->GetActorLocation() - Start, Direction));
		Distance = FMath::Clamp(ToTarget - LandShortOfTarget, MinJumpDistance, MaxJumpDistance);
	}
	// 막혀 있으면 갈 수 있는 곳까지 줄인다. 어디도 안 되면 제자리에서 뛴다.
	FBossLeapParams Leap;
	Leap.Height = JumpHeight;
	FVector Landing = Start;
	for (float Try = Distance; Try >= 0.0f; Try -= 100.0f)
	{
		Leap.Distance = Try;
		if (BossMovementSafety::LeapPath(Boss, Start, Direction, Leap, Landing)) { break; }
		Landing = Start;
	}
	JumpStart = Start;
	JumpLanding = Landing;
	LiftOffTime = Anim->Montage_GetPosition(AttackMontage);
	bAirborne = true;
	Boss->SetAttackTracking(false);
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Movement->StopMovementImmediately();
	if (bFlightFromRootMotion)
	{
		// 애니메이션이 그린 비행 구간의 수평 거리(월드 단위)를 실제 착지 거리에 맞춘다. 높이는 그대로 둔다.
		const FVector Authored = Boss->GetMesh()->GetComponentTransform().TransformVector(
			AttackMontage->ExtractRootMotionFromTrackRange(LiftOffTime, LiftOffTime + AirTime,
				FAnimExtractContext(static_cast<double>(LiftOffTime), true)).GetTranslation());
		const double AuthoredDistance = Authored.Size2D();
		FlightHorizontalScale = AuthoredDistance > 1.0 ? static_cast<float>(FVector::Dist2D(Start, Landing) / AuthoredDistance) : 1.0f;
		PreviousRootMotionPostConvert = Movement->ProcessRootMotionPostConvertToWorld;
		Movement->ProcessRootMotionPostConvertToWorld.BindUObject(this, &ThisClass::ScaleFlightRootMotion);
	}
	Movement->SetMovementMode(MOVE_Flying);
#if ENABLE_DRAW_DEBUG
	if (bShowDebug)
	{
		DrawDebugSphere(Boss->GetWorld(), JumpLanding + Direction * HitForwardOffset, HitRadius, 24, FColor::Orange, false, AirTime + 1.0f);
	}
#endif
}

void UStalkerBodySlamAbility::UpdateWindupApproach(float DeltaSeconds)
{
	Super::UpdateWindupApproach(DeltaSeconds);
	if (!bAirborne || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !Anim->Montage_IsPlaying(AttackMontage))
	{
		Land();
		return;
	}
	// 몽타주 위치로 진행도를 잡아 애니메이션 공중 자세와 맞춘다.
	const float Alpha = FMath::Clamp((Anim->Montage_GetPosition(AttackMontage) - LiftOffTime) / AirTime, 0.0f, 1.0f);
	if (bFlightFromRootMotion)
	{
		// 이동은 루트 모션(ScaleFlightRootMotion)이 한다. 애니메이션 비행 구간이 끝나면 내려놓는다.
		if (Alpha >= 1.0f) { Land(); }
		return;
	}
	const FVector2D Curve = AirCurve(Alpha);
	FVector Location = FMath::Lerp(JumpStart, JumpLanding, Curve.X);
	Location.Z = FMath::Lerp(JumpStart.Z, JumpLanding.Z, Alpha) + JumpHeight * Curve.Y;
	Boss->SetActorLocation(Location);
	if (Alpha >= 1.0f) { Land(); }
}

void UStalkerBodySlamAbility::Land()
{
	bAirborne = false;
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	if (bFlightFromRootMotion)
	{
		if (Movement->ProcessRootMotionPostConvertToWorld.IsBoundToObject(this))
		{
			Movement->ProcessRootMotionPostConvertToWorld = PreviousRootMotionPostConvert;
		}
		PreviousRootMotionPostConvert.Unbind();
		// 루트 모션이 착지 높이까지 내려와 있다. Falling이 바닥을 찾아 Walking으로 돌린다.
		Movement->SetMovementMode(MOVE_Falling);
		return;
	}
	Boss->SetActorLocation(JumpLanding);
	Movement->StopMovementImmediately();
	Movement->SetMovementMode(MOVE_Walking);
}

FTransform UStalkerBodySlamAbility::ScaleFlightRootMotion(const FTransform& RootMotion,
	UCharacterMovementComponent* Movement, float DeltaSeconds)
{
	FTransform Result = PreviousRootMotionPostConvert.IsBound()
		? PreviousRootMotionPostConvert.Execute(RootMotion, Movement, DeltaSeconds) : RootMotion;
	FVector Translation = Result.GetTranslation();
	Translation.X *= FlightHorizontalScale;
	Translation.Y *= FlightHorizontalScale;
	Result.SetTranslation(Translation);
	return Result;
}

void UStalkerBodySlamAbility::ApplyHit()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || !Boss->HasAuthority() || Boss->IsDead() || Boss->IsStaggered()) { return; }
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	if (!Pattern) { return; }
	const FVector Origin = Boss->GetActorLocation() + Boss->GetActorForwardVector().GetSafeNormal2D() * HitForwardOffset;
#if ENABLE_DRAW_DEBUG
	if (bShowDebug) { DrawDebugSphere(Boss->GetWorld(), Origin, HitRadius, 24, FColor::Red, false, 1.0f); }
#endif
	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(StalkerBodySlam), false, Boss);
	Boss->GetWorld()->SweepMultiByProfile(Hits, Origin, Origin, FQuat::Identity,
		TEXT("EnemyAttack"), FCollisionShape::MakeSphere(HitRadius), QueryParams);
	TSet<AActor*> HitActors;
	for (const FHitResult& Hit : Hits)
	{
		if (!IsActive() || Boss->IsDead() || Boss->IsStaggered()) { break; }
		AActor* HitActor = Hit.GetActor();
		if (!IsValid(HitActor) || HitActor == Boss || HitActors.Contains(HitActor)) { continue; }
		HitActors.Add(HitActor);
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
		Params.Target = HitActor;
		Params.HitResult = Hit;
		Params.HitId = TEXT("BodySlam");
		Params.AttackDirection = HitActor->GetActorLocation() - Origin;
		Params.bCanBeGuarded = bHitCanBeGuarded;
		Params.FixedDamage = Pattern->Damage;
		Params.PoiseDamage = Pattern->PoiseDamage;
		Params.ReactionStage = Pattern->ReactionStage;
		Params.AttackTag = HitAttackTag;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}
