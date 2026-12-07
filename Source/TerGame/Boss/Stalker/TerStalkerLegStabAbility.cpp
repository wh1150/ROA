#include "Boss/Stalker/TerStalkerLegStabAbility.h"

#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/Stalker/TerStalkerBossCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UStalkerLegStabAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	LegIndex = INDEX_NONE;
	bHit = false;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || IsRepositioning() || !UsesStabLeg()) { return; }

	AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	if (!Boss || !Gait || !AI || !IsValid(AI->TargetActor) || !UseLeg(ChooseLeg(AI->TargetActor->GetActorLocation())))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	StartTracking();
}

int32 UStalkerLegStabAbility::ChooseLeg(const FVector& Goal) const
{
	// 타겟이 추적 사각형 안에 들어 있는 다리를 먼저 보고, 그중(없으면 전체에서) 타겟 방향에 가장 가까운 다리를 고른다.
	const AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	const UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	if (!Gait) { return INDEX_NONE; }
	const FVector Center = Boss->GetActorLocation();
	const FVector ToGoal = (Goal - Center).GetSafeNormal2D();
	float BestScore = -BIG_NUMBER;
	int32 Chosen = INDEX_NONE;
	for (int32 Index = 0; Index < Gait->GetLegCount(); ++Index)
	{
		FTerGaitLegState Leg;
		const FString Foot = Gait->GetLegState(Index, Leg) ? Leg.FootBone.ToString() : FString();
		if (!Foot.StartsWith(TEXT("foot"))) { continue; }
		const FName Thigh(TEXT("thigh") + Foot.Mid(4));
		if (!Boss->GetMesh()->DoesSocketExist(Thigh)) { continue; }
		const FVector Axis = (Leg.FootLocation - Center).GetSafeNormal2D();
		bool bInside = false;
		ClampToTrackArea(Boss->GetMesh()->GetSocketLocation(Thigh), Axis, Goal, &bInside);
		const float Score = FVector::DotProduct(Axis, ToGoal) + (bInside ? 2.0f : 0.0f);
		if (Score > BestScore)
		{
			BestScore = Score;
			Chosen = Index;
		}
	}
	return Chosen;
}

bool UStalkerLegStabAbility::UseLeg(int32 Index)
{
	AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	FTerGaitLegState Leg;
	if (!Gait || !Gait->GetLegState(Index, Leg)) { return false; }
	const FString Foot = Leg.FootBone.ToString();
	if (!Foot.StartsWith(TEXT("foot"))) { return false; }
	const FName Thigh(TEXT("thigh") + Foot.Mid(4));
	const FName Ball(TEXT("ball") + Foot.Mid(4));
	if (!Boss->GetMesh()->DoesSocketExist(Thigh) || !Boss->GetMesh()->DoesSocketExist(Ball)) { return false; }
	LegIndex = Index;
	ThighSocket = Thigh;
	BallSocket = Ball;
	LegAxis = Boss->GetActorQuat().UnrotateVector((Leg.FootLocation - Boss->GetActorLocation()).GetSafeNormal2D());
	GroundZ = static_cast<float>(Leg.FootLocation.Z);
	return true;
}

int32 UStalkerLegStabAbility::FindLeg(FName FootBone) const
{
	const AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	const UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	return Gait ? Gait->FindLegIndex(FootBone) : INDEX_NONE;
}

void UStalkerLegStabAbility::StartTracking()
{
	AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	if (!Gait || !AI || !IsValid(AI->TargetActor) || LegIndex == INDEX_NONE) { return; }
	Target = ClampToTrackArea(GetHip(), GetLegAxis(), AI->TargetActor->GetActorLocation());
	Gait->SetAttackLeg(LegIndex, Target);
	LastTrackTime = Boss->GetWorld()->GetTimeSeconds();
	// 이동 입력은 매 프레임 소비되므로 고정 주기 타이머가 아니라 매 틱 한 번씩 갱신한다
	// (고정 주기면 프레임이 짧을 때 입력이 빠진 프레임에 제동이 걸려 걷지 못한다).
	bTracking = true;
	TrackTimer = Boss->GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::UpdateTarget);
}

void UStalkerLegStabAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	StopTracking();
	if (AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo()))
	{
		if (UTerGaitStateComponent* Gait = Boss->GetGaitState(); Gait && Gait->GetAttackLeg() == LegIndex)
		{
			Gait->ClearAttackLeg();
		}
	}
	LegIndex = INDEX_NONE;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UStalkerLegStabAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (!UsesStabLeg()) { return; }
	// Commit에서 목표를 고정하고, 꽂히는 순간(AttackWindow.Begin) 한 번 판정한다.
	if (EventData.EventTag == BossGameplayTags::Event_Commit) { StopTracking(); }
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_Begin && !bHit)
	{
		StopTracking();
		ApplyHit();
	}
}

void UStalkerLegStabAbility::UpdateTarget()
{
	AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	if (!IsActive() || !Gait || !AI || !IsValid(AI->TargetActor) || LegIndex == INDEX_NONE)
	{
		StopTracking();
		return;
	}
	const double Now = Boss->GetWorld()->GetTimeSeconds();
	const float Dt = static_cast<float>(Now - LastTrackTime);
	LastTrackTime = Now;
	const FVector Hip = GetHip();
	const FVector Goal = AI->TargetActor->GetActorLocation();
	bool bInside = false;
	const FVector Desired = ClampToTrackArea(Hip, GetLegAxis(), Goal, &bInside);
	if (ShouldFollowTarget() && !bInside)
	{
		// 패턴 중에는 몸 회전이 꺼져 있으므로 이동 입력만 주면 방향 그대로 옆/뒤로도 걷는다.
		Boss->AddMovementInput((Goal - Boss->GetActorLocation()).GetSafeNormal2D(), 1.0f);
	}
	Target = FMath::VInterpConstantTo(Target, Desired, Dt, TargetTrackSpeed);
	Gait->SetAttackLeg(LegIndex, Target);
#if ENABLE_DRAW_DEBUG
	if (bShowDebug)
	{
		DrawDebugSphere(Boss->GetWorld(), Target, 40.0f, 8, FColor::Yellow, false, 0.05f);
		DrawTrackArea(Hip, GetLegAxis(), GroundZ);
	}
#endif
	if (bTracking)
	{
		TrackTimer = Boss->GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::UpdateTarget);
	}
}

void UStalkerLegStabAbility::StopTracking()
{
	bTracking = false;
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TrackTimer);
	}
}

void UStalkerLegStabAbility::ApplyHit()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || !Boss->HasAuthority() || Boss->IsDead() || Boss->IsStaggered() || BallSocket.IsNone()) { return; }
	bHit = true;
	const FVector Origin = Boss->GetMesh()->GetSocketLocation(BallSocket);
#if ENABLE_DRAW_DEBUG
	if (bShowDebug) { DrawDebugSphere(Boss->GetWorld(), Origin, HitRadius, 16, FColor::Red, false, 1.0f); }
#endif
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	if (!Pattern) { return; }
	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(StalkerLegStab), false, Boss);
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
		Params.HitId = TEXT("LegStab");
		Params.AttackDirection = HitActor->GetActorLocation() - Origin;
		Params.bCanBeGuarded = bHitCanBeGuarded;
		Params.FixedDamage = Pattern->Damage * GetHitScale();
		Params.PoiseDamage = Pattern->PoiseDamage * GetHitScale();
		Params.ReactionStage = Pattern->ReactionStage;
		Params.AttackTag = HitAttackTag;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}

FVector UStalkerLegStabAbility::ClampToTrackArea(const FVector& Hip, const FVector& Axis, const FVector& Goal, bool* bOutInside) const
{
	const FVector Side(-Axis.Y, Axis.X, 0.0f);
	const FVector Offset = Goal - Hip;
	const float Along = static_cast<float>(FVector::DotProduct(Offset, Axis));
	const float Across = static_cast<float>(FVector::DotProduct(Offset, Side));
	const float ClampedAlong = FMath::Clamp(Along, TrackNear, FMath::Max(TrackNear, TrackFar));
	const float ClampedAcross = FMath::Clamp(Across, -TrackHalfWidth, TrackHalfWidth);
	if (bOutInside) { *bOutInside = ClampedAlong == Along && ClampedAcross == Across; }
	FVector Result = Hip + Axis * ClampedAlong + Side * ClampedAcross;
	Result.Z = Goal.Z;
	return Result;
}

void UStalkerLegStabAbility::DrawTrackArea(const FVector& Hip, const FVector& Axis, float Z) const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* World = GetWorld();
	if (!World) { return; }
	const FVector Side(-Axis.Y, Axis.X, 0.0f);
	const FVector Base(Hip.X, Hip.Y, Z + 5.0f);
	const FVector Corners[4] = {
		Base + Axis * TrackNear - Side * TrackHalfWidth, Base + Axis * TrackFar - Side * TrackHalfWidth,
		Base + Axis * TrackFar + Side * TrackHalfWidth, Base + Axis * TrackNear + Side * TrackHalfWidth };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		DrawDebugLine(World, Corners[Index], Corners[(Index + 1) % 4], FColor::Green, false, 0.05f, 0, 6.0f);
	}
#endif
}

FVector UStalkerLegStabAbility::GetHip() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	return Boss && !ThighSocket.IsNone() ? Boss->GetMesh()->GetSocketLocation(ThighSocket) : FVector::ZeroVector;
}

FVector UStalkerLegStabAbility::GetLegAxis() const
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	return Avatar ? Avatar->GetActorQuat().RotateVector(LegAxis).GetSafeNormal2D() : LegAxis;
}
