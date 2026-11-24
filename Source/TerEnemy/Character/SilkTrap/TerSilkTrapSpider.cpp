#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "Common/TerSilkTrapAttackGroup.h"

#include "Animation/AnimSequence.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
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
}

void ATerSilkTrapSpider::BeginPlay()
{
	Super::BeginPlay();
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
		PlayAnim(IdleAnim, true);
		return;
	}
	if (Distance > AttackRange)
	{
		AddMovementInput((PlayerLocation - GetActorLocation()).GetSafeNormal2D());
		PlayAnim(MoveAnim, true);
		return;
	}

	FaceTowards(PlayerLocation, DeltaSeconds, 10.0f);
	if (GetWorld()->GetTimeSeconds() >= NextAttackTime) StartAttack();
	else PlayAnim(IdleAnim, true);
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
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Light;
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

bool ATerSilkTrapSpider::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	if (GetTrapState() != ETerSilkTrapState::Active || bDying) return false;

	// 어느 쪽이든 공격을 끊고 그 자리에 멈춘다. 이후의 피격은 무시한다.
	bDying = true;
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) Group->FinishAttack(this);
	GetWorldTimerManager().ClearTimer(AttackHitTimer);
	GetWorldTimerManager().ClearTimer(AttackEndTimer);
	bAttacking = false;
	GetCharacterMovement()->StopMovementImmediately();

	// 공격자 반대 방향으로 넘어지는 자세를 맞춘다. 피격 폭발은 플레이어를 해치지 않는다.
	GetCharacterMovement()->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.0, (-HitDirection).Rotation().Yaw, 0.0));
	PlayAnim(KnockAnim, false);
	GetWorldTimerManager().SetTimer(KnockTimer, this, &ThisClass::StartKnockFuse, KnockAnimLandTime, false);
	return true;
}

void ATerSilkTrapSpider::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTerSilkTrapAttackGroup* Group = AttackGroup.Get()) Group->FinishAttack(this);
	Super::EndPlay(EndPlayReason);
}
