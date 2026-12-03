#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "Common/TerSilkTrapAttackGroup.h"
#include "Character/TerMuleCarrier.h"

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

ATerSilkTrapSpider::ATerSilkTrapSpider(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapSpider");
}

void ATerSilkTrapSpider::SetAttackGroup(UTerSilkTrapAttackGroup* InGroup)
{
	AttackGroup = InGroup;
	if (InGroup) InGroup->AddMember(this);
}

void ATerSilkTrapSpider::AddMuleToAvoid(ATerMuleCarrier* Mule)
{
	if (!IsValid(Mule)) return;
	MulesToAvoid.RemoveAllSwap([](const TWeakObjectPtr<ATerMuleCarrier>& Entry) { return !Entry.IsValid(); });
	MulesToAvoid.AddUnique(Mule);
	GetCapsuleComponent()->IgnoreActorWhenMoving(Mule, true);
	Mule->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
}

FVector ATerSilkTrapSpider::GetMuleFootAvoidanceGoal(const FVector& Goal, const FVector& TargetLocation) const
{
	const FVector From = GetCharacterMovement()->GetActorFeetLocation();
	const FVector Direction = (Goal - From).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) return Goal;
	// A preference, not a blocker: keep room for the spider capsule and the foot's visible mechanism.
	const double Radius = GetCapsuleComponent()->GetScaledCapsuleRadius() + 65.0;
	double NearestAlong = FMath::Min(FVector::Dist2D(From, Goal), 600.0);
	FVector NearestFoot = FVector::ZeroVector;
	bool bDetour = false;
	for (const TWeakObjectPtr<ATerMuleCarrier>& WeakMule : MulesToAvoid)
	{
		const ATerMuleCarrier* Mule = WeakMule.Get();
		if (!Mule || FVector::DistSquared2D(From, Mule->GetActorLocation()) > FMath::Square(1500.0)) continue;
		TArray<FVector, TInlineAllocator<4>> Contacts;
		Mule->GetSpiderAvoidanceContacts(Contacts);
		for (FVector Foot : Contacts)
		{
			if (FMath::Abs(Foot.Z - From.Z) > 150.0 || FVector::DistSquared2D(TargetLocation, Foot) < FMath::Square(Radius)) continue;
			Foot.Z = From.Z;
			const double Along = FVector::DotProduct(Foot - From, Direction);
			const bool bInside = FVector::DistSquared2D(From, Foot) < FMath::Square(Radius);
			if ((!bInside && Along < 0.0) || Along > NearestAlong) continue;
			const FVector Closest = FMath::ClosestPointOnSegment(Foot, From, FVector(Goal.X, Goal.Y, From.Z));
			if (FVector::DistSquared2D(Closest, Foot) >= FMath::Square(Radius)) continue;
			NearestAlong = FMath::Max(0.0, Along);
			NearestFoot = Foot;
			bDetour = true;
		}
	}
	if (!bDetour) return Goal;
	const FVector Away = (From - NearestFoot).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Away.IsNearlyZero() ? Direction : Away);
	const double Distance = FVector::Dist2D(From, NearestFoot);
	if (Distance <= Radius) return NearestFoot + (Away.IsNearlyZero() ? Side : Away) * (Radius * 1.2);
	const double TangentAlong = FMath::Square(Radius) / Distance;
	const double TangentSide = Radius * FMath::Sqrt(FMath::Max(0.0, 1.0 - FMath::Square(Radius / Distance)));
	const FVector Left = NearestFoot + (Away * TangentAlong + Side * TangentSide) * 1.2;
	const FVector Right = NearestFoot + (Away * TangentAlong - Side * TangentSide) * 1.2;
	return FVector::DistSquared2D(Left, Goal) <= FVector::DistSquared2D(Right, Goal) ? Left : Right;
}

bool ATerSilkTrapSpider::CanJoinGroupAttack(const APawn* Target) const
{
	// 공격을 시작할 수 있는 조건. TickTrap과 공격 그룹(두 번째 공격권 후보)이 같이 쓴다.
	const UWorld* World = GetWorld();
	return World && IsValid(Target) && GetTrapState() == ETerSilkTrapState::Active && !AttackAnims.IsEmpty()
		&& !bAttacking && !bDying && !bStaggered && !bCrawling && World->GetTimeSeconds() >= NextAttackTime
		&& FVector::Dist(Target->GetActorLocation(), GetActorLocation()) <= AttackRange;
}

FVector ATerSilkTrapSpider::ComputeSurroundGoal(const FVector& From, const FVector& TargetLocation, const float SlotAngle,
	const float Radius, const float ArcStepDegrees)
{
	// 지금 방위에서 맡은 방위 쪽으로 최대 ArcStepDegrees만 돌고, 거리는 조금씩 좁힌다. 반대편 자리도 대상을 가로지르지 않고 돌아서 간다.
	FVector Offset = From - TargetLocation;
	Offset.Z = 0.0;
	const double Distance = Offset.Size();
	const double Current = Distance > 1.0 ? FMath::Atan2(Offset.Y, Offset.X) : static_cast<double>(SlotAngle);
	const double Step = FMath::DegreesToRadians(FMath::Max(ArcStepDegrees, 0.0f));
	const double Bearing = Current + FMath::Clamp(FMath::FindDeltaAngleRadians(Current, static_cast<double>(SlotAngle)), -Step, Step);
	const double Ring = Distance <= Radius ? Radius : FMath::Max(static_cast<double>(Radius), Distance * 0.85);
	return TargetLocation + FVector(FMath::Cos(Bearing), FMath::Sin(Bearing), 0.0) * Ring;
}

float ATerSilkTrapSpider::GetSurroundAngle(const APawn* Target) const
{
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) return Group->GetSurroundAngle(this);
	const FVector Offset = GetActorLocation() - Target->GetActorLocation();
	return static_cast<float>(FMath::Atan2(Offset.Y, Offset.X));
}

bool ATerSilkTrapSpider::MoveTowardsSurround(const APawn* Target, const FVector& Goal)
{
	AAIController* AI = Cast<AAIController>(GetController());
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!AI || !Navigation || !IsValid(Target)) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bMoving = AI->GetMoveStatus() == EPathFollowingStatus::Moving;
	// 경로는 SurroundRepathInterval마다만 다시 구한다. 실패했으면 그동안은 곧장 다가가는 이동으로 대신한다.
	if (Now < NextSurroundRepathTime) return bMoving || !bSurroundNavFailed;
	NextSurroundRepathTime = Now + FMath::Max(SurroundRepathInterval, 0.05f);
	FVector GoalOnFloor = GetMuleFootAvoidanceGoal(Goal, Target->GetActorLocation());
	GoalOnFloor.Z = Target->GetActorLocation().Z - Target->GetSimpleCollisionHalfHeight();
	FNavLocation StartOnNav, GoalOnNav;
	const FNavAgentProperties& Agent = GetNavAgentPropertiesRef();
	bSurroundNavFailed = !Navigation->ProjectPointToNavigation(GetCharacterMovement()->GetActorFeetLocation(), StartOnNav, FVector(50, 50, 200), &Agent)
		|| !Navigation->ProjectPointToNavigation(GoalOnFloor, GoalOnNav, FVector(100, 100, 200), &Agent);
	if (bSurroundNavFailed && !GoalOnFloor.Equals(FVector(Goal.X, Goal.Y, GoalOnFloor.Z), 1.0))
	{
		// A foot preference must not prevent an otherwise reachable approach.
		GoalOnFloor.X = Goal.X;
		GoalOnFloor.Y = Goal.Y;
		bSurroundNavFailed = !Navigation->ProjectPointToNavigation(GetCharacterMovement()->GetActorFeetLocation(), StartOnNav, FVector(50, 50, 200), &Agent)
			|| !Navigation->ProjectPointToNavigation(GoalOnFloor, GoalOnNav, FVector(100, 100, 200), &Agent);
	}
	if (!bSurroundNavFailed && (!bMoving || FVector::DistSquared2D(GoalOnNav.Location, SurroundNavGoal) > FMath::Square(60.0)))
	{
		FAIMoveRequest Request(GoalOnNav.Location);
		Request.SetUsePathfinding(true);
		Request.SetProjectGoalLocation(false);
		Request.SetAllowPartialPath(true);
		Request.SetAcceptanceRadius(30.0f);
		Request.SetReachTestIncludesAgentRadius(false);
		Request.SetReachTestIncludesGoalRadius(false);
		Request.SetCanStrafe(true);
		SurroundNavGoal = GoalOnNav.Location;
		bSurroundNavFailed = AI->MoveTo(Request).Code == EPathFollowingRequestResult::Failed;
	}
	if (bSurroundNavFailed && bMoving) AI->StopMovement();
	return !bSurroundNavFailed;
}

void ATerSilkTrapSpider::StopNavMove()
{
	if (AAIController* AI = Cast<AAIController>(GetController()); AI && AI->GetMoveStatus() != EPathFollowingStatus::Idle)
		AI->StopMovement();
	NextSurroundRepathTime = 0.0;
}

void ATerSilkTrapSpider::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ATerMuleCarrier> It(GetWorld()); It; ++It) AddMuleToAvoid(*It);
	SetBlocksCharacters(true);
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}

void ATerSilkTrapSpider::CrawlDownCarrier(const TArray<FVector>& Path, const float Speed, const float AttackDelay)
{
	if (Path.IsEmpty() || GetTrapState() == ETerSilkTrapState::Dead) return;
	bCrawling = true;
	CrawlPath = Path;
	CrawlIndex = 0;
	CrawlSpeed = FMath::Max(Speed, 10.0f);
	CrawlAttackDelay = AttackDelay;
	StopNavMove();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetHurtboxEnabled(false);
	SetBlocksCharacters(false);
	if (bMountedInArmor && FlightFoldAnim)
	{
		ArmorUnfoldRemaining = 0.55f;
		PlayAnim(FlightFoldAnim, false, -FlightFoldAnim->GetPlayLength() / ArmorUnfoldRemaining);
	}
	else PlayAnim(MoveAnim, true);
}

void ATerSilkTrapSpider::UnfoldFromSidePort(const float FlightSeconds)
{
	if (FlightFoldAnim)
		PlayAnim(FlightFoldAnim, false, -FlightFoldAnim->GetPlayLength() / FlightSeconds);
}

void ATerSilkTrapSpider::HoldInCarrierArmor()
{
	bCrawling = true;
	bMountedInArmor = true;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetHurtboxEnabled(false);
	SetBlocksCharacters(false);
	if (FlightFoldAnim)
	{
		PlayAnim(FlightFoldAnim, false, 0.0f);
		GetMesh()->SetPosition(FlightFoldAnim->GetPlayLength(), false);
	}
}

void ATerSilkTrapSpider::UpdateCrawl(const float DeltaSeconds)
{
	if (CrawlPath.IsEmpty()) return;
	if (bMountedInArmor)
	{
		ArmorUnfoldRemaining -= DeltaSeconds;
		if (ArmorUnfoldRemaining > 0.0f) return;
		bMountedInArmor = false;
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		PlayAnim(MoveAnim, true);
		return;
	}
	// 정해진 경로를 일정 속도로 따라가며 진행 방향(경사 포함)을 바라본다.
	FVector Location = GetActorLocation();
	float Remaining = CrawlSpeed * DeltaSeconds;
	while (Remaining > 0.0f && CrawlPath.IsValidIndex(CrawlIndex))
	{
		const FVector ToNext = CrawlPath[CrawlIndex] - Location;
		const float Distance = ToNext.Size();
		if (Distance <= Remaining)
		{
			Location = CrawlPath[CrawlIndex++];
			Remaining -= Distance;
		}
		else
		{
			Location += ToNext / Distance * Remaining;
			Remaining = 0.0f;
		}
	}
	FRotator Facing = GetActorRotation();
	if (CrawlPath.IsValidIndex(CrawlIndex) && !(CrawlPath[CrawlIndex] - Location).IsNearlyZero())
	{
		Facing = (CrawlPath[CrawlIndex] - Location).Rotation();
		Facing.Pitch = FMath::Clamp(Facing.Pitch, -70.0, 70.0);
		Facing.Roll = 0.0;
	}
	SetActorLocationAndRotation(Location, FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 10.0f));
	if (CrawlPath.IsValidIndex(CrawlIndex)) return;
	FinishCarrierCrawl();
}

void ATerSilkTrapSpider::FinishCarrierCrawl()
{
	if (!bCrawling) return;
	bCrawling = false;
	CrawlPath.Reset();
	if (bMountedInArmor)
	{
		bMountedInArmor = false;
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
	if (GetTrapState() == ETerSilkTrapState::Dead) return;
	NextAttackTime = FMath::Max(NextAttackTime, GetWorld()->GetTimeSeconds() + CrawlAttackDelay);
	SetActorRotation(FRotator(0.0, GetActorRotation().Yaw, 0.0));
	SetHurtboxEnabled(true);
	SetBlocksCharacters(true);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	PlayAnim(IdleAnim, true);
}

void ATerSilkTrapSpider::TickTrap(const float DeltaSeconds, APawn* Player)
{
	if (bCrawling)
	{
		UpdateCrawl(DeltaSeconds);
		return;
	}
	if (bStaggered)
	{
		UpdateStagger(DeltaSeconds);
		return;
	}
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) Player = Group->GetTarget();
	if (!Player || bDying) return;
	const FVector PlayerLocation = Player->GetActorLocation();
	const float Distance = FVector::Dist(PlayerLocation, GetActorLocation());

	if (GetTrapState() != ETerSilkTrapState::Active) return;

	if (bAttacking)
	{
		FaceTowards(PlayerLocation, DeltaSeconds, 6.0f);
		return;
	}
	if (Distance > AggroRadius)
	{
		StopNavMove();
		PlayAnim(IdleAnim, true);
		return;
	}
	const float SlotAngle = GetSurroundAngle(Player);
	if (Distance > AttackRange)
	{
		// 곧장 달려들지 않고 네브메시 경로로 맡은 방위 쪽을 돌아 감싸듯 다가간다. 다가가는 동안은 진행 방향을 본다.
		GetCharacterMovement()->bOrientRotationToMovement = true;
		const FVector Goal = ComputeSurroundGoal(GetActorLocation(), PlayerLocation, SlotAngle, SurroundRadius, SurroundArcStep);
		if (!bSurroundTarget || !MoveTowardsSurround(Player, Goal))
			AddMovementInput((PlayerLocation - GetActorLocation()).GetSafeNormal2D());
		PlayAnim(MoveAnim, true);
		return;
	}

	// 사거리 안에서는 늘 대상을 바라본다(공격권을 기다리는 동안 자리로 돌아 들어갈 때도).
	GetCharacterMovement()->bOrientRotationToMovement = false;
	FaceTowards(PlayerLocation, DeltaSeconds, 10.0f);
	if (CanJoinGroupAttack(Player)) StartAttack();
	if (bAttacking) return;
	const FVector Slot = PlayerLocation + FVector(FMath::Cos(SlotAngle), FMath::Sin(SlotAngle), 0.0) * SurroundRadius;
	if (bSurroundTarget && FVector::DistSquared2D(Slot, GetActorLocation()) > FMath::Square(60.0)
		&& MoveTowardsSurround(Player, ComputeSurroundGoal(GetActorLocation(), PlayerLocation, SlotAngle, SurroundRadius, SurroundArcStep)))
	{
		PlayAnim(MoveAnim, true);
		return;
	}
	StopNavMove();
	PlayAnim(IdleAnim, true);
}

void ATerSilkTrapSpider::StartAttack()
{
	if (AttackAnims.IsEmpty()) return;
	UAnimSequence* Anim = AttackAnims[FMath::RandHelper(AttackAnims.Num())];
	if (!Anim) return;
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get())
	{
		if (!Group->TryBeginAttack(this)) return;
	}

	bAttacking = true;
	StopNavMove();
	GetCharacterMovement()->StopMovementImmediately();

	// 판정까지의 선딜레이는 공격마다 같게 맞춘다: 가장 늦게 판정하는 공격(양손)에 맞춰 빠른 공격(한손)은 판정 전까지 느리게 재생한다.
	const float Length = Anim->GetPlayLength();
	const float HitAnimTime = Length * AttackHitTimeRatio;
	float HitTime = FMath::Max(HitAnimTime, 0.01f);
	for (const UAnimSequence* Other : AttackAnims)
	{
		if (Other) HitTime = FMath::Max(HitTime, Other->GetPlayLength() * AttackHitTimeRatio);
	}
	PlayAnim(Anim, false, HitAnimTime > 0.0f ? HitAnimTime / HitTime : 1.0f);
	GetWorldTimerManager().SetTimer(AttackHitTimer, this, &ThisClass::AttackHitCheck, HitTime, false);
	GetWorldTimerManager().SetTimer(AttackEndTimer, this, &ThisClass::EndAttack, HitTime + (Length - HitAnimTime), false);
}

void ATerSilkTrapSpider::AttackHitCheck()
{
	// 판정 이후는 원래 속도로 재생한다.
	GetMesh()->SetPlayRate(1.0f);
	UWorld* World = GetWorld();
	if (!World) return;

	const FVector Center = GetActorLocation() + GetActorForwardVector() * AttackReach;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSilkTrapSpiderMelee), false, this);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByProfile(Overlaps, Center, FQuat::Identity, TEXT("EnemyAttack"), FCollisionShape::MakeSphere(AttackRadius), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!VictimPawn || !VictimPawn->IsPlayerControlled() || !Victim->Implements<UTerDamageable>()) continue;

		FVector Closest = Victim->GetActorLocation();
		if (const UPrimitiveComponent* Component = Overlap.GetComponent()) Component->GetClosestPointOnCollision(Center, Closest);
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(Victim);
		Hit.Component = Overlap.Component;
		Hit.Location = Hit.ImpactPoint = Closest;
		Hit.ImpactNormal = (Center - Closest).GetSafeNormal();
		Hit.TraceStart = GetActorLocation();
		Hit.TraceEnd = Closest;

		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = AbilitySystem;
		HitParams.Target = Victim;
		HitParams.SourceObject = this;
		HitParams.HitResult = Hit;
		HitParams.HitId = TEXT("SilkTrapSpiderMelee");
		HitParams.AttackDirection = (Victim->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		HitParams.bCanBeGuarded = true;
		HitParams.FixedDamage = GetPlayerShield(Victim) > 0.0f ? MeleeDamage : MeleeNoShieldDamage;
		HitParams.PoiseDamage = MeleePoiseDamage;
		// 맞으면 휘청거린다(중간 피격 반응). 뒤로 밀리는 건 플레이어 전투 컴포넌트가 이 HitId로 처리한다.
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Medium;
		FTerCombatHitDispatcher::Dispatch(HitParams);
		break;
	}
}

void ATerSilkTrapSpider::EndAttack()
{
	bAttacking = false;
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) Group->FinishAttack(this);
	NextAttackTime = GetWorld()->GetTimeSeconds() + AttackCooldown;
}

bool ATerSilkTrapSpider::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	// 실크트랩(쳐낸 베티 등)의 폭발은 맞은 횟수와 상관없이 한 번에 터뜨린다.
	const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid() ? Request.DamageSpec : Request.PoiseDamageSpec;
	const UObject* Source = Spec.IsValid() ? Spec.Data->GetContext().GetSourceObject() : nullptr;
	TGuardValue<bool> LethalGuard(bLethalHit, Source && Source != this && Source->IsA<ATerSilkTrap>());
	return Super::ReceiveCombatHit(Request);
}

void ATerSilkTrapSpider::UpdateStagger(const float DeltaSeconds)
{
	// 맞은 방향으로 살짝 미끄러졌다가(감속), 제자리에서 중심을 잡은 뒤 다시 다가온다.
	StaggerElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(StaggerElapsed / FMath::Max(HitSlideDuration, 0.01f), 0.0f, 1.0f);
	const float Progress = 1.0f - FMath::Square(1.0f - Alpha);
	if (Progress > StaggerProgress)
	{
		// 붙어 있던 상대(엘리)와 겹친 채 맞아도 빠져나오며 밀리고, 벽에 닿으면 표면을 따라 미끄러진다.
		UCharacterMovementComponent* Movement = GetCharacterMovement();
		const FVector Delta = StaggerDirection * (HitSlideDistance * (Progress - StaggerProgress));
		FHitResult Hit;
		Movement->SafeMoveUpdatedComponent(Delta, GetActorQuat(), true, Hit);
		// SlideAlongSurface is public on UMovementComponent (protected only in the character override it dispatches to).
		if (Hit.IsValidBlockingHit()) static_cast<UMovementComponent*>(Movement)->SlideAlongSurface(Delta, 1.0f - Hit.Time, Hit.Normal, Hit, true);
		StaggerProgress = Progress;
	}
	if (StaggerElapsed >= FMath::Max(HitSlideDuration, 0.01f) + FMath::Max(HitRecoverTime, 0.0f)) bStaggered = false;
}

bool ATerSilkTrapSpider::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	if (GetTrapState() != ETerSilkTrapState::Active || bDying) return false;

	// 어느 쪽이든 공격을 끊고 그 자리에 멈춘다.
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) Group->FinishAttack(this);
	GetWorldTimerManager().ClearTimer(AttackHitTimer);
	GetWorldTimerManager().ClearTimer(AttackEndTimer);
	bAttacking = false;
	StopNavMove();
	GetCharacterMovement()->StopMovementImmediately();
	if (!bLethalHit && ++HitsTaken < HitsToKill)
	{
		// 죽지 않는 피격: 뒤로 밀리기만 한다(밀리는 중이라도 다시 처음부터).
		bStaggered = true;
		StaggerElapsed = StaggerProgress = 0.0f;
		StaggerDirection = HitDirection.GetSafeNormal2D();
		if (StaggerDirection.IsNearlyZero()) StaggerDirection = -GetActorForwardVector().GetSafeNormal2D();
		PlayAnim(IdleAnim, true);
		return true;
	}
	// 마지막 피격이나 실크트랩 폭발: 넘어져 터진다. 이후의 피격은 무시한다.
	bDying = true;
	bStaggered = false;

	// 공격자 반대 방향으로 넘어지는 자세를 맞춘다. 피격 폭발은 플레이어를 해치지 않는다.
	GetCharacterMovement()->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.0, (-HitDirection).Rotation().Yaw, 0.0));
	PlayAnim(KnockAnim, false);
	GetWorldTimerManager().SetTimer(KnockTimer, this, &ThisClass::StartKnockFuse, KnockAnimLandTime, false);
	return true;
}

void ATerSilkTrapSpider::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const TWeakObjectPtr<ATerMuleCarrier>& WeakMule : MulesToAvoid)
		if (ATerMuleCarrier* Mule = WeakMule.Get()) Mule->GetCapsuleComponent()->IgnoreActorWhenMoving(this, false);
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) Group->FinishAttack(this);
	Super::EndPlay(EndPlayReason);
}
