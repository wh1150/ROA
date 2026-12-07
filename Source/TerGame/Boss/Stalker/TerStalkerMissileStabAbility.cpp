#include "Boss/Stalker/TerStalkerMissileStabAbility.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/Projectile/TerBossMissileLanding.h"
#include "Boss/Projectile/TerStalkerMissileActor.h"
#include "Boss/Stalker/TerStalkerBossCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossAnimNotifyState.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

void UStalkerMissileStabAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	CurrentSection = NAME_None;
	StabsStarted = 0;
	ClearArmedMissiles();
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || IsRepositioning()) { return; }
	EnterSection(MissileSection);
}

void UStalkerMissileStabAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	// 아직 쏘지 않은 미사일과 그 경고를 치운다. 이미 날아간 미사일은 그대로 착탄한다.
	ClearArmedMissiles();
	CurrentSection = NAME_None;
	SetPlayRate(1.0f);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UStalkerMissileStabAbility::SetNextSection(FName From, FName To) const
{
	const ACharacter* Boss = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->Montage_SetNextSection(From, To, AttackMontage);
	}
}

void UStalkerMissileStabAbility::SetPlayRate(float Rate) const
{
	const ACharacter* Boss = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && Anim->Montage_IsPlaying(AttackMontage)) { Anim->Montage_SetPlayRate(AttackMontage, Rate); }
}

const FStalkerMissileCycle& UStalkerMissileStabAbility::GetCycle() const
{
	static const FStalkerMissileCycle Default;
	return Cycles.IsEmpty() ? Default : Cycles[FMath::Clamp(StabsStarted, 0, Cycles.Num() - 1)];
}

void UStalkerMissileStabAbility::UpdateWindupApproach(float DeltaSeconds)
{
	if (!IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !Anim->Montage_IsPlaying(AttackMontage)) { return; }
	const FName Section = Anim->Montage_GetCurrentSection(AttackMontage);
	if (Section != CurrentSection) { EnterSection(Section); }
	if (Section == MissileSection)
	{
		Boss->SetAnimRootMotionTranslationScale(1.0f);
		return;
	}
	if (Section == ApproachSection)
	{
		UpdateApproach(DeltaSeconds);
		return;
	}
	// 찍기 섹션: 내딛는 전진, 온 체중 찍기의 쏟아짐과 다리를 뽑고 물러나는 루트 모션은 그대로 쓰고(바닥이 끊기면
	// 이동 안전 검사가 이 뒤에 0으로 막는다), 추적 구간에만 맞춤 이동을 더한다.
	Boss->SetAnimRootMotionTranslationScale(1.0f);
	UpdateStrikeAlign(DeltaSeconds);
}

void UStalkerMissileStabAbility::UpdateStrikeAlign(float DeltaSeconds)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	const UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	UCharacterMovementComponent* Movement = Boss ? Boss->GetCharacterMovement() : nullptr;
	if (!Anim || !Movement) { return; }
	FVector Desired = FVector::ZeroVector;
	const float TimeToCommit = GetTimeToCommit(Boss);
	if (AlignSpeed > 0.0f && AI && IsValid(AI->TargetActor) && Boss->IsTrackingAttackTarget() && TimeToCommit > 0.0f
		&& !Boss->IsDead() && !Boss->IsStaggered() && Movement->IsMovingOnGround())
	{
		// 찍는 순간의 몸 위치 = 지금 + 그때까지 남은 루트 모션(마지막 찍기는 확정 뒤에도 앞으로 쏟아진다).
		const float Position = Anim->Montage_GetPosition(AttackMontage);
		const float StrikeTime = GetNextStrikeTime(Position);
		FVector RootAhead = FVector::ZeroVector;
		if (StrikeTime > Position)
		{
			RootAhead = Boss->GetMesh()->GetComponentTransform().TransformVector(AttackMontage->ExtractRootMotionFromTrackRange(
				Position, StrikeTime, FAnimExtractContext(static_cast<double>(Position), true)).GetTranslation())
				* Boss->GetAnimRootMotionTranslationScale();
		}
		const FVector Location = Boss->GetActorLocation();
		FVector Delta = AI->TargetActor->GetActorLocation() - Boss->GetActorForwardVector() * StrikePoint.X
			- Boss->GetActorRightVector() * StrikePoint.Y - (Location + RootAhead);
		Delta.Z = 0.0f;
		const float Distance = static_cast<float>(Delta.Size());
		if (Distance > AlignTolerance)
		{
			const FVector Direction = Delta / Distance;
			if (BossMovementSafety::GroundPath(Boss, Location, Location + Direction * FMath::Min(Distance, 200.0f)))
			{
				Desired = Direction * FMath::Min(AlignSpeed, Distance / FMath::Max(TimeToCommit, 0.1f));
			}
		}
	}
	AlignVelocity = FMath::VInterpConstantTo(AlignVelocity, Desired, DeltaSeconds, AlignSpeed / AlignAccelTime);
	if (AlignVelocity.IsNearlyZero() || DeltaSeconds <= 0.0f) { return; }
	// 몽타주 루트 모션이 캐릭터 무브먼트 속도를 덮어쓰므로(이동 입력/더하기 루트 모션 소스가 무시된다) 직접 쓸어 옮긴다.
	FHitResult Hit;
	Movement->SafeMoveUpdatedComponent(AlignVelocity * DeltaSeconds, Boss->GetActorQuat(), true, Hit);
	if (Hit.IsValidBlockingHit()) { AlignVelocity = FVector::ZeroVector; }
}

float UStalkerMissileStabAbility::GetNextStrikeTime(float Position) const
{
	float Best = -1.0f;
	if (!AttackMontage) { return Best; }
	for (const FAnimNotifyEvent& Event : AttackMontage->Notifies)
	{
		const UBossAnimNotifyState* Window = Cast<UBossAnimNotifyState>(Event.NotifyStateClass);
		const float Time = Event.GetTriggerTime();
		if (Window && Window->BeginEventTag == BossGameplayTags::Event_AttackWindow_Begin && Time > Position
			&& (Best < 0.0f || Time < Best))
		{
			Best = Time;
		}
	}
	return Best;
}

void UStalkerMissileStabAbility::EnterSection(FName Section)
{
	const FName Previous = CurrentSection;
	CurrentSection = Section;
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	if (Section == MissileSection)
	{
		Boss->SetAttackTracking(false);
		SetNextSection(MissileSection, ApproachSection);
		SetPlayRate(GetCycle().PlayRate);
		ArmMissiles(GetCycle());
	}
	else if (Section == ApproachSection)
	{
		ApproachElapsed = 0.0f;
		bApproachToMissile = IsStrikeSection(Previous);
		SetPlayRate(1.0f);
		SetNextSection(ApproachSection, ApproachSection);
		Boss->ConfigureAttackTracking(ApproachTurnSpeed, 180.0f);
		Boss->SetAttackTracking(false);
		Boss->SetAttackTracking(true);
		AttackPhase = EBossAttackPhase::Windup;
	}
	else if (IsStrikeSection(Section))
	{
		// 더블스탭을 처음부터: 선딜 회전/접근 한도를 새로 세고, 타겟에 가까운 앞다리를 다시 고른다.
		Boss->SetAttackTracking(false);
		Boss->ConfigureAttackTracking(TrackingTurnSpeed, TrackingMaxAngle);
		Boss->SetAnimRootMotionTranslationScale(1.0f);
		SetPlayRate(1.0f);
		AttackPhase = EBossAttackPhase::Windup;
		AlignVelocity = FVector::ZeroVector;
		++StabsStarted;
		// Stab 뒤에는 Finale가 이어져 있으므로 다음 사이클로 명시해 돌린다(Approach에서 거리를 보고 Missile로). Finale는 몽타주 끝까지 간다.
		SetNextSection(Section, Section == StabSection ? ApproachSection : NAME_None);
	}
}

void UStalkerMissileStabAbility::UpdateApproach(float DeltaSeconds)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim) { return; }
	ApproachElapsed += DeltaSeconds;
	float Scale = 0.0f;
	bool bReady = !AI || !IsValid(AI->TargetActor) || ApproachElapsed >= ApproachMaxTime;
	if (!bReady)
	{
		const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
		const float Distance = static_cast<float>(Offset.Size2D());
		const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw));
		bReady = bApproachToMissile ? Distance <= MissileMaxDistance : Distance <= StabStartDistance && Angle <= MaxStartAngle;
		// 타겟을 향한 만큼만 걷는다(옆/뒤면 돌기부터). 너무 가까우면 돌기만 한다.
		const float Facing = FMath::Max(0.0f, static_cast<float>(FVector::DotProduct(Boss->GetActorForwardVector(), Offset.GetSafeNormal2D())));
		Scale = Distance > ApproachMinDistance ? Facing : 0.0f;
	}
	if (bReady)
	{
		const FName Next = bApproachToMissile ? MissileSection : (IsLastCycle() ? FinaleSection : StabSection);
		Anim->Montage_JumpToSection(Next, AttackMontage);
		EnterSection(Next);
		return;
	}
	Boss->SetAnimRootMotionTranslationScale(Scale);
}

TArray<FVector2D> UStalkerMissileStabAbility::GetLayoutOffsets(const FStalkerMissileCycle& Cycle, float Distance) const
{
	TArray<FVector2D> Offsets;
	if (Cycle.Layout == EStalkerMissileLayout::Random) { return Offsets; }
	// 가운데는 벽형에서 멀 때만 채운다: 제자리에 버티지 못하게 해 보스 앞으로 나오게 한다.
	const bool bCenter = Cycle.Layout == EStalkerMissileLayout::Wall && Distance >= WallCenterMinDistance;
	const int32 Centers = bCenter ? HerdCenterCount : 0;
	for (int32 Index = 0; Index < Centers; ++Index) { Offsets.Add(FVector2D::ZeroVector); }
	// 각 띠 위에 고르게 놓는다(한 발이면 띠 가운데).
	const auto Spread = [](int32 Index, int32 Count) { return Count > 1 ? static_cast<float>(Index) / (Count - 1) : 0.5f; };
	if (Cycle.Layout == EStalkerMissileLayout::Wall)
	{
		// 뒤 띠, 그다음 양옆 띠를 뒤에서 보스 앞까지 WallSpacing 간격으로(가까워도 타겟 조금 앞까지는 막는다).
		// 가운데선(카메라가 보는 곳)에는 폭발 중심을 두지 않는다: 양쪽에 반씩, 안쪽 발은 가운데에서 WallBackInnerOffset
		// 떨어뜨려(폭발 반지름이면 가운데에서 서로 맞닿는다) 바깥 발(WallHalfWidth)과 겹쳐 놓는다.
		const int32 PerSide = FMath::Max(1, WallBackCount / 2);
		for (const float Sign : {-1.0f, 1.0f})
		{
			for (int32 Index = 0; Index < PerSide; ++Index)
			{
				const float Y = PerSide > 1 ? FMath::Lerp(WallBackInnerOffset, WallHalfWidth, Spread(Index, PerSide)) : WallBackInnerOffset;
				Offsets.Add(FVector2D(WallBehind, Sign * Y));
			}
		}
		// 접근 시간이 다 돼 멀리서 쏘더라도 길은 MissileMaxDistance만큼만 잇는다.
		const float End = FMath::Min(WallBossGap - FMath::Min(Distance, MissileMaxDistance), -WallBehind * 0.5f);
		for (float Along = WallBehind - WallSpacing; Along >= End; Along -= WallSpacing)
		{
			Offsets.Add(FVector2D(Along, -WallHalfWidth));
			Offsets.Add(FVector2D(Along, WallHalfWidth));
		}
		return Offsets;
	}
	// Horseshoe: 앞(+X, 보스 반대쪽)을 0도로 양쪽으로 펼치고, 보스 쪽(180도) HerdGapAngle만 비운다.
	const int32 Rest = Cycle.Missiles - Centers;
	const float Half = FMath::DegreesToRadians(180.0f - HerdGapAngle * 0.5f);
	for (int32 Index = 0; Index < Rest; ++Index)
	{
		const float Angle = FMath::Lerp(-Half, Half, Spread(Index, Rest));
		Offsets.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * HerdRadius);
	}
	return Offsets;
}

void UStalkerMissileStabAbility::ArmMissiles(const FStalkerMissileCycle& Cycle)
{
	ClearArmedMissiles();
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	const ACharacter* TargetCharacter = AI ? Cast<ACharacter>(AI->TargetActor) : nullptr;
	UWorld* World = Boss ? Boss->GetWorld() : nullptr;
	if (!World || !TargetCharacter || !MissileClass || !Boss->HasAuthority()) { return; }
	const FVector Center = TargetCharacter->GetActorLocation();
	const FRotator Rotation = (Center - Boss->GetActorLocation()).GetSafeNormal2D().Rotation();
	const FVector Forward = Rotation.Vector();
	const TArray<FVector2D> Layout = GetLayoutOffsets(Cycle, static_cast<float>(FVector::Dist2D(Center, Boss->GetActorLocation())));
	const float Rate = FMath::Max(0.1f, Cycle.PlayRate);
	const int32 Count = Layout.IsEmpty() ? Cycle.Missiles : Layout.Num();
	struct FSpot { FVector Point; FVector Normal; double Depth; };
	TArray<FSpot> Spots;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FHitResult Ground;
		if (Layout.IsValidIndex(Index))
		{
			// 정한 자리 근처(서지 못하는 곳이면 조금 더 넓게)에서 찾는다.
			const FVector Point = Center + Rotation.RotateVector(FVector(Layout[Index], 0.0f));
			if (!BossMissileLanding::FindPoint(World, Boss, TargetCharacter, Point, Rotation, FVector2D(80.0f), Ground)
				&& !BossMissileLanding::FindPoint(World, Boss, TargetCharacter, Point, Rotation, FVector2D(300.0f), Ground)) { continue; }
		}
		else if (!BossMissileLanding::FindPoint(World, Boss, TargetCharacter, Center, Rotation, ImpactAreaSize, Ground)) { continue; }
		// 깊이: 보스->타겟 방향으로 얼마나 먼가. 배치형은 정한 줄(X)을 써서 같은 줄이 함께 뜨게 한다.
		const double Depth = Layout.IsValidIndex(Index) ? Layout[Index].X : FVector::DotProduct(Ground.ImpactPoint - Center, Forward);
		Spots.Add({ Ground.ImpactPoint, Ground.ImpactNormal, bArmFarFirst ? -Depth : Depth });
	}
	Spots.StableSort([](const FSpot& A, const FSpot& B) { return A.Depth < B.Depth; });
	int32 Step = 0;
	for (int32 Index = 0; Index < Spots.Num(); ++Index)
	{
		if (Index > 0 && Spots[Index].Depth - Spots[Index - 1].Depth > 1.0) { ++Step; }
		// 이 미사일을 쏠 노티파이(좌우 한 쌍씩 0.1초 간격, 재생 속도 배) 기준의 예상 대기 시간. 경고가 차오르는 속도에만 쓴다.
		const int32 Volley = Index * VolleyNotifyCount / Spots.Num();
		PendingMissiles.Add({ Spots[Index].Point, Spots[Index].Normal, Step, (MissileLeadTime + 0.1f * (Volley / 2)) / Rate });
	}
	ArmedMissiles.SetNum(PendingMissiles.Num());
	PendingFlightDuration = Cycle.FlightDuration;
	ArmStartTime = World->GetTimeSeconds();
	ArmNextStep();
	const float StepInterval = ArmInterval / Rate;
	if (PendingMissiles.IsValidIndex(NextToArm))
	{
		if (StepInterval <= 0.0f) { while (PendingMissiles.IsValidIndex(NextToArm)) { ArmNextStep(); } }
		else { World->GetTimerManager().SetTimer(ArmTimer, FTimerDelegate::CreateUObject(this, &UStalkerMissileStabAbility::ArmNextStep), StepInterval, true); }
	}
}

void UStalkerMissileStabAbility::ArmNextStep()
{
	while (PendingMissiles.IsValidIndex(NextToArm) && PendingMissiles[NextToArm].Step <= ArmStep) { ArmMissileAt(NextToArm); }
	++ArmStep;
	if (!PendingMissiles.IsValidIndex(NextToArm))
	{
		if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(ArmTimer); }
	}
}

void UStalkerMissileStabAbility::ArmMissileAt(int32 Index)
{
	// 순서대로만 띄운다: Index까지 밀린 발을 모두 띄운다.
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UWorld* World = Boss ? Boss->GetWorld() : nullptr;
	while (NextToArm <= Index && PendingMissiles.IsValidIndex(NextToArm))
	{
		const int32 Current = NextToArm++;
		if (!World || !MissileClass) { continue; }
		const FPendingMissile& Pending = PendingMissiles[Current];
		FActorSpawnParameters Spawn;
		Spawn.Owner = Boss;
		Spawn.Instigator = Boss;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStalkerMissileActor* Missile = World->SpawnActor<AStalkerMissileActor>(MissileClass,
			Boss->GetActorLocation(), Boss->GetActorRotation(), Spawn);
		if (!Missile) { continue; }
		Missile->ExplosionRadius = ExplosionRadius;
		Missile->ExplosionDamage = MissileDamage;
		Missile->ExplosionPoiseDamage = MissilePoiseDamage;
		if (MissileReactionStage.IsValid()) { Missile->ExplosionReactionStage = MissileReactionStage; }
		Missile->FlightDuration = PendingFlightDuration;
		const float Elapsed = World->GetTimeSeconds() - ArmStartTime;
		if (!Missile->Arm(Pending.Point, Pending.Normal, FMath::Max(0.0f, Pending.FireTime - Elapsed)))
		{
			Missile->Destroy();
			continue;
		}
		ArmedMissiles[Current] = Missile;
	}
}

void UStalkerMissileStabAbility::FireMissile(bool bLeft)
{
	const ACharacter* Boss = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	const TArray<FName>& Sockets = bLeft ? LeftLaunchSockets : RightLaunchSockets;
	if (!Boss || Sockets.IsEmpty()) { return; }
	// 이번 노티파이 몫: 전체를 VolleyNotifyCount개 노티파이에 고르게 나눈다(많으면 한 번에 여러 발).
	const int32 Total = ArmedMissiles.Num();
	const int32 Volley = VolleyIndex++;
	const int32 Count = (Volley + 1) * Total / VolleyNotifyCount - Volley * Total / VolleyNotifyCount;
	for (int32 Shot = 0; Shot < Count && ArmedMissiles.IsValidIndex(FiredMissiles); )
	{
		// 경고가 아직 안 떴으면(줄 간격이 노티파이보다 느릴 때) 이 발까지 당겨 띄운다.
		ArmMissileAt(FiredMissiles);
		AStalkerMissileActor* Missile = ArmedMissiles[FiredMissiles++];
		if (!IsValid(Missile) || !Missile->IsArmed()) { continue; }
		int32& Shots = bLeft ? LeftShots : RightShots;
		const FName Socket = Sockets[Shots++ % Sockets.Num()];
		const FTransform Launch = Boss->GetMesh()->DoesSocketExist(Socket)
			? Boss->GetMesh()->GetSocketTransform(Socket, RTS_World) : Boss->GetActorTransform();
		if (!Missile->Fire(Launch)) { Missile->Destroy(); }
		++Shot;
	}
}

void UStalkerMissileStabAbility::ClearArmedMissiles()
{
	for (AStalkerMissileActor* Missile : ArmedMissiles)
	{
		if (IsValid(Missile) && Missile->IsArmed()) { Missile->Destroy(); }
	}
	ArmedMissiles.Reset();
	PendingMissiles.Reset();
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(ArmTimer); }
	NextToArm = 0;
	ArmStep = 0;
	FiredMissiles = 0;
	VolleyIndex = 0;
	LeftShots = 0;
	RightShots = 0;
}

void UStalkerMissileStabAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (!IsActive() || CurrentSection != MissileSection) { return; }
	if (EventData.EventTag == BossGameplayTags::Event_Missile_Left) { FireMissile(true); }
	else if (EventData.EventTag == BossGameplayTags::Event_Missile_Right) { FireMissile(false); }
}
